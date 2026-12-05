// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "video_core/renderer_vulkan/nvn/nvn_sparse_runs.h"

using namespace Vulkan::Nvn;

namespace {
constexpr SparseTileRunLimits LIMITS{SPARSE_RUN_MAX_TEXELS, SPARSE_RUN_MAX_WIDTH,
                                    SPARSE_RUN_MAX_HEIGHT, SPARSE_RUN_MAX_RECTS};

SparseTileRect Tile(u32 level, u32 layer, u32 x, u32 y, u32 width = 512, u32 height = 512) {
    return {level, layer, x, y, width, height};
}
} // namespace

TEST_CASE("Sparse tile runs: adjacent tiles of one row are encoded together", "[nvn]") {
    const SparseTileRect rects[] = {Tile(0, 0, 0, 0), Tile(0, 0, 512, 0), Tile(0, 0, 1024, 0)};
    const SparseTileRuns runs = GroupSparseTileRects(rects, LIMITS);
    REQUIRE(runs.runs.size() == 1);
    CHECK(runs.runs[0].x == 0);
    CHECK(runs.runs[0].width == 1536);
    CHECK(runs.runs[0].height == 512);
    CHECK(runs.runs[0].count == 3);
    CHECK(runs.runs[0].first == 0);
    REQUIRE(runs.order.size() == 3);
    for (u32 i = 0; i < 3; ++i) {
        CHECK(runs.order[i] == i);
    }
}

TEST_CASE("Sparse tile runs: a gap in a row keeps two runs", "[nvn]") {
    const SparseTileRect rects[] = {Tile(0, 0, 0, 0), Tile(0, 0, 1536, 0)};
    const SparseTileRuns runs = GroupSparseTileRects(rects, LIMITS);
    REQUIRE(runs.runs.size() == 2);
    CHECK(runs.runs[0].x == 0);
    CHECK(runs.runs[1].x == 1536);
}

TEST_CASE("Sparse tile runs: levels, layers and separate rows never merge", "[nvn]") {
    const SparseTileRect rects[] = {
        Tile(0, 0, 0, 0),
        Tile(1, 0, 0, 0),
        Tile(0, 1, 0, 0),
        Tile(0, 0, 0, 1024),
    };
    const SparseTileRuns runs = GroupSparseTileRects(rects, LIMITS);
    CHECK(runs.runs.size() == 4);
}

TEST_CASE("Sparse tile runs: rows stacked over the same x range are one run", "[nvn]") {
    const SparseTileRect rects[] = {
        Tile(0, 0, 0, 0),
        Tile(0, 0, 512, 0),
        Tile(0, 0, 0, 512),
        Tile(0, 0, 512, 512),
    };
    const SparseTileRuns runs = GroupSparseTileRects(rects, LIMITS);
    REQUIRE(runs.runs.size() == 1);
    CHECK(runs.runs[0].width == 1024);
    CHECK(runs.runs[0].height == 1024);
    CHECK(runs.runs[0].count == 4);
    CHECK(runs.order.size() == 4);
}

TEST_CASE("Sparse tile runs: a row of another width is not stacked", "[nvn]") {
    const SparseTileRect rects[] = {Tile(0, 0, 0, 0), Tile(0, 0, 0, 512, 256)};
    const SparseTileRuns runs = GroupSparseTileRects(rects, LIMITS);
    CHECK(runs.runs.size() == 2);
}

TEST_CASE("Sparse tile runs: the texel limit splits a row", "[nvn]") {
    // 2048x2048 tiles (4 Mi texels each) with a 3 Mi texel limit: one per run.
    const SparseTileRect rects[] = {
        Tile(0, 0, 0, 0, 2048, 2048),
        Tile(0, 0, 2048, 0, 2048, 2048),
        Tile(0, 0, 4096, 0, 2048, 2048),
    };
    const SparseTileRuns runs = GroupSparseTileRects(rects, {u64{3} << 20, SPARSE_RUN_MAX_WIDTH,
                                              SPARSE_RUN_MAX_HEIGHT, SPARSE_RUN_MAX_RECTS});
    CHECK(runs.runs.size() == 3);
}

TEST_CASE("Sparse tile runs: the rect limit splits a row", "[nvn]") {
    const SparseTileRect rects[] = {Tile(0, 0, 0, 0), Tile(0, 0, 512, 0), Tile(0, 0, 1024, 0)};
    const SparseTileRuns runs = GroupSparseTileRects(rects, {SPARSE_RUN_MAX_TEXELS, SPARSE_RUN_MAX_WIDTH,
                                       SPARSE_RUN_MAX_HEIGHT, 2});
    REQUIRE(runs.runs.size() == 2);
    CHECK(runs.runs[0].count == 2);
    CHECK(runs.runs[1].count == 1);
    CHECK(runs.runs[1].x == 1024);
}

TEST_CASE("Sparse tile runs: the input order does not change the runs", "[nvn]") {
    const SparseTileRect rects[] = {Tile(0, 0, 512, 0), Tile(0, 0, 0, 0)};
    const SparseTileRuns runs = GroupSparseTileRects(rects, LIMITS);
    REQUIRE(runs.runs.size() == 1);
    CHECK(runs.runs[0].x == 0);
    REQUIRE(runs.order.size() == 2);
    // The run reads the right-hand tile second in the input first in the run.
    CHECK(runs.order[0] == 1);
    CHECK(runs.order[1] == 0);
}

TEST_CASE("Sparse tile runs: an empty upload makes no runs", "[nvn]") {
    const SparseTileRuns runs = GroupSparseTileRects({}, LIMITS);
    CHECK(runs.runs.empty());
    CHECK(runs.order.empty());
}

TEST_CASE("Sparse tile runs: one rect is a run of itself", "[nvn]") {
    const SparseTileRect rects[] = {Tile(3, 7, 4096, 2048)};
    const SparseTileRuns runs = GroupSparseTileRects(rects, LIMITS);
    REQUIRE(runs.runs.size() == 1);
    CHECK(runs.runs[0].level == 3);
    CHECK(runs.runs[0].layer == 7);
    CHECK(runs.runs[0].x == 4096);
    CHECK(runs.runs[0].y == 2048);
    CHECK(runs.runs[0].width == 512);
    CHECK(runs.runs[0].height == 512);
    CHECK(runs.runs[0].count == 1);
}

TEST_CASE("Sparse tile runs: a run never grows past the widest scratch image", "[nvn]") {
    // As many 512-wide tiles as fit one scratch width, then one more: two runs.
    constexpr u32 PER_ROW = SPARSE_RUN_MAX_WIDTH / 512;
    std::vector<SparseTileRect> rects(PER_ROW + 1);
    for (u32 i = 0; i < PER_ROW + 1; ++i) {
        rects[i] = Tile(0, 0, i * 512, 0);
    }
    const SparseTileRuns runs = GroupSparseTileRects(rects, LIMITS);
    REQUIRE(runs.runs.size() == 2);
    CHECK(runs.runs[0].width == PER_ROW * 512);
    CHECK(runs.runs[0].count == PER_ROW);
    CHECK(runs.runs[1].x == PER_ROW * 512);
    CHECK(runs.runs[1].count == 1);
}

TEST_CASE("Sparse tile runs: a column never grows past the tallest scratch image", "[nvn]") {
    // A 512-wide column of tiles, limited to two rows tall.
    SparseTileRect rects[4];
    for (u32 i = 0; i < 4; ++i) {
        rects[i] = Tile(0, 0, 0, i * 512);
    }
    const SparseTileRuns runs = GroupSparseTileRects(
        rects, {SPARSE_RUN_MAX_TEXELS, SPARSE_RUN_MAX_WIDTH, 1024, SPARSE_RUN_MAX_RECTS});
    REQUIRE(runs.runs.size() == 2);
    CHECK(runs.runs[0].height == 1024);
    CHECK(runs.runs[0].count == 2);
    CHECK(runs.runs[1].y == 1024);
}

TEST_CASE("Sparse tile runs: a rect wider than a scratch image goes on its own", "[nvn]") {
    const SparseTileRect rects[] = {Tile(0, 0, 0, 0, 16384, 1), Tile(0, 0, 16384, 0, 16384, 1)};
    CHECK_FALSE(SparseTileRectsFit(rects, LIMITS));
    const SparseTileRuns runs = OneRunPerRect(rects);
    REQUIRE(runs.runs.size() == 2);
    CHECK(runs.runs[0].width == 16384);
    CHECK(runs.runs[0].height == 1);
    CHECK(runs.runs[0].first == 0);
    CHECK(runs.runs[1].first == 1);
    CHECK(runs.order[1] == 1);
}

TEST_CASE("Sparse tile runs: tiles that fit a scratch image are grouped", "[nvn]") {
    const SparseTileRect rects[] = {Tile(0, 0, 0, 0), Tile(0, 0, 512, 0)};
    CHECK(SparseTileRectsFit(rects, LIMITS));
}
