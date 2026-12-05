// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// Grouping of the tile rects of one sparse stand-in upload into the runs encoded together.
//
// A BC stand-in upload pays one scratch fill, one encode dispatch and one barrier pair for every
// chunk, whatever the chunk's size (Recorder::RecordBcUpload). A sparse atlas streams whole blocks
// of tiles as the camera moves, and each of those tiles used to be its own chunk: Mario Kart
// World's lightmap atlas uploaded ~1068 times in 60 presents with about five 512x512 tiles in
// each, 4636 ms of GPU time in that window (Veshiru 4.1.0 log). Rects that lie next to each other
// in one level and layer are one rect, so they are grouped into runs: rows first, then rows
// stacked on each other. A run is still cut to the texel and rect limits a scratch fill allows.

#pragma once

#include <algorithm>
#include <span>
#include <tuple>
#include <vector>

#include "common/common_types.h"

namespace Vulkan::Nvn {

/// One rect of a stand-in upload: `width` x `height` texels at (`x`, `y`) of `level`, `layer`.
struct SparseTileRect {
    u32 level{};
    u32 layer{};
    u32 x{};
    u32 y{};
    u32 width{};
    u32 height{};
};

/// A group of rects the caller encodes as one chunk.
struct SparseTileRun {
    u32 level{};
    u32 layer{};
    u32 x{};
    u32 y{};
    u32 width{};
    u32 height{};
    u32 first{}; ///< the run's first member in `SparseTileRuns::order`
    u32 count{}; ///< its members, contiguous in `order`
};

/// The runs of an upload, and the order in which they read its rects: `order[run.first ..
/// run.first + run.count)` are input indices, left to right, top to bottom.
struct SparseTileRuns {
    std::vector<u32> order;
    std::vector<SparseTileRun> runs;
};

/// Limits of one run: its texels (the scratch fill's budget), its width (the scratch image's
/// extent) and its rect count.
struct SparseTileRunLimits {
    u64 max_texels{};
    u32 max_width{};
    u32 max_height{};
    u32 max_rects{};
};

/// A sparse upload's runs: 4 Mi texels (16 MiB of RGBA8 in the scratch, a quarter of
/// BC_SCRATCH_BUDGET), 2048 texels wide and tall (a scratch that grows to cover two run shapes
/// stays at 16 MiB), 64 rects at most: sixteen 512x512 tiles at a time, on a card that is already
/// short of memory.
inline constexpr u64 SPARSE_RUN_MAX_TEXELS = u64{4} << 20;
inline constexpr u32 SPARSE_RUN_MAX_WIDTH = 2048;
inline constexpr u32 SPARSE_RUN_MAX_HEIGHT = 2048;
inline constexpr u32 SPARSE_RUN_MAX_RECTS = 64;

/// One run per rect, in input order: the shape a caller takes when a rect is larger than a scratch
/// image may be (a 64 KiB tile of a level one texel high is 16384x1), where grouping would only
/// move the problem into the scratch.
[[nodiscard]] inline SparseTileRuns OneRunPerRect(std::span<const SparseTileRect> rects) {
    SparseTileRuns out;
    out.order.resize(rects.size());
    out.runs.reserve(rects.size());
    for (u32 i = 0; i < rects.size(); ++i) {
        out.order[i] = i;
        out.runs.push_back({
            .level = rects[i].level,
            .layer = rects[i].layer,
            .x = rects[i].x,
            .y = rects[i].y,
            .width = rects[i].width,
            .height = rects[i].height,
            .first = i,
            .count = 1,
        });
    }
    return out;
}

/// Whether every rect fits a scratch image of these limits (a rect that does not must go on its
/// own: see `OneRunPerRect`).
[[nodiscard]] inline bool SparseTileRectsFit(std::span<const SparseTileRect> rects,
                                             SparseTileRunLimits limits) {
    return std::ranges::all_of(rects, [limits](const SparseTileRect& rect) {
        return rect.width <= limits.max_width && rect.height <= limits.max_height;
    });
}

/// Groups `rects` into runs. Rects of one level and layer that touch along x in one row, or rows
/// that touch along y over the same x range, become one run while its texels stay under
/// `limits.max_texels` and its rect count under `limits.max_rects`. Rects never move between
/// levels, layers or across a gap. The runs read their rects in row-major order.
[[nodiscard]] inline SparseTileRuns GroupSparseTileRects(std::span<const SparseTileRect> rects,
                                                         SparseTileRunLimits limits) {
    SparseTileRuns out;
    if (rects.empty() || limits.max_rects == 0 || limits.max_texels == 0) {
        return out;
    }
    const auto texels_of = [](const SparseTileRect& rect) {
        return u64{rect.width} * rect.height;
    };
    // Row-major by level, layer, y, x: neighbours end up adjacent in the order.
    out.order.resize(rects.size());
    for (u32 i = 0; i < rects.size(); ++i) {
        out.order[i] = i;
    }
    std::ranges::stable_sort(out.order, [&](u32 a, u32 b) {
        const SparseTileRect& ra = rects[a];
        const SparseTileRect& rb = rects[b];
        return std::tuple{ra.level, ra.layer, ra.y, ra.x, ra.width} <
               std::tuple{rb.level, rb.layer, rb.y, rb.x, rb.width};
    });
    struct Row {
        SparseTileRun run;
        u64 texels;
    };
    std::vector<Row> rows;
    rows.reserve(out.order.size());
    size_t index = 0;
    while (index < out.order.size()) {
        const SparseTileRect& head = rects[out.order[index]];
        u32 count = 1;
        u64 texels = texels_of(head);
        while (index + count < out.order.size()) {
            const SparseTileRect& previous = rects[out.order[index + count - 1]];
            const SparseTileRect& next = rects[out.order[index + count]];
            const bool same_row = next.level == previous.level && next.layer == previous.layer &&
                                  next.y == previous.y && next.height == previous.height &&
                                  next.x == previous.x + previous.width;
            const u64 next_texels = texels_of(next);
            const u32 width = next.x + next.width - head.x;
            if (!same_row || count >= limits.max_rects || width > limits.max_width ||
                texels + next_texels > limits.max_texels) {
                break;
            }
            texels += next_texels;
            ++count;
        }
        const SparseTileRect& last = rects[out.order[index + count - 1]];
        rows.push_back({{
                            .level = head.level,
                            .layer = head.layer,
                            .x = head.x,
                            .y = head.y,
                            .width = last.x + last.width - head.x,
                            .height = head.height,
                            .first = static_cast<u32>(index),
                            .count = count,
                        },
                        texels});
        index += count;
    }
    // Columns: rows of one level and layer that touch along y over the same x range.
    std::vector<Row> merged;
    merged.reserve(rows.size());
    for (const Row& row : rows) {
        if (!merged.empty()) {
            Row& previous = merged.back();
            const bool stackable =
                previous.run.level == row.run.level && previous.run.layer == row.run.layer &&
                previous.run.x == row.run.x && previous.run.width == row.run.width &&
                previous.run.y + previous.run.height == row.run.y &&
                previous.run.height + row.run.height <= limits.max_height &&
                previous.run.count + row.run.count <= limits.max_rects;
            const u64 texels = previous.texels + row.texels;
            if (stackable && texels <= limits.max_texels) {
                previous.run.height += row.run.height;
                previous.run.count += row.run.count;
                previous.texels = texels;
                continue;
            }
        }
        merged.push_back(row);
    }
    out.runs.reserve(merged.size());
    for (const Row& row : merged) {
        out.runs.push_back(row.run);
    }
    return out;
}

} // namespace Vulkan::Nvn
