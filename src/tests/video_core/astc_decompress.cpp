// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <cstdint>
#include <random>
#include <span>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "common/common_types.h"
#include "video_core/textures/astc.h"

namespace {

u64 Fnv1a(std::span<const u8> bytes, u64 hash) {
    for (const u8 byte : bytes) {
        hash = (hash ^ byte) * 1099511628211ULL;
    }
    return hash;
}

// FNV-1a of the RGBA output for 4096 pseudo-random 16-byte blocks (seeded std::mt19937_64, which
// is portable), decoded by the implementation before the per-texel interpolation was hoisted.
// Random blocks cover every partition count, endpoint mode (HDR ones too), dual plane and void
// extent blocks, and the invalid ones that decode to the error fill.
u64 DecodedHash(u32 block_width, u32 block_height, bool single_partition) {
    std::mt19937_64 rng(0x4153544300ULL + block_width * 16 + block_height);
    std::vector<u8> blocks(4096 * 16);
    for (u8& byte : blocks) {
        byte = static_cast<u8>(rng());
    }
    if (single_partition) {
        for (size_t i = 1; i < blocks.size(); i += 16) {
            blocks[i] &= static_cast<u8>(~0x18);
        }
    }
    // A 64 block wide image with a cropped right and bottom edge.
    const u32 width = 64 * block_width - 3;
    const u32 height = 64 * block_height - 2;
    std::vector<u8> output(size_t{width} * height * 4);
    Tegra::Texture::ASTC::Decompress(blocks, width, height, 1, block_width, block_height, output);
    return Fnv1a(output, 14695981039346656037ULL);
}

// FNV-1a of the RGBA output for all 2048 block modes, 16 pseudo-random blocks each, from the same
// implementation as above. The generator clears the partition bits of alternating groups of 2048
// blocks (i / 2048 % 2 != 0), so every block in those groups has one partition. This reaches the
// fast path for LDR blocks with every weight grid, encoding and dual plane layout, and every form
// it leaves out.
u64 BlockModesHash(u32 block_width, u32 block_height) {
    std::mt19937_64 rng(0x4D4F444500ULL + block_width * 16 + block_height);
    std::vector<u8> blocks(2048 * 16 * 16);
    for (size_t i = 0; i < blocks.size() / 16; ++i) {
        u64 low = (rng() & ~u64{0x7FF}) | (i % 2048);
        if (i / 2048 % 2 != 0) {
            low &= ~u64{0x1800};
        }
        const u64 high = rng();
        for (size_t byte = 0; byte < 8; ++byte) {
            blocks[i * 16 + byte] = static_cast<u8>(low >> (byte * 8));
            blocks[i * 16 + 8 + byte] = static_cast<u8>(high >> (byte * 8));
        }
    }
    // Two layers with a cropped right and bottom edge.
    const u32 width = 128 * block_width - 1;
    const u32 height = 128 * block_height - 3;
    std::vector<u8> output(size_t{width} * height * 2 * 4);
    Tegra::Texture::ASTC::Decompress(blocks, width, height, 2, block_width, block_height, output);
    return Fnv1a(output, 14695981039346656037ULL);
}

} // Anonymous namespace

#ifdef NDEBUG
// Invalid random blocks hit assert(false) in the decoder, so this runs in release builds only.
TEST_CASE("ASTC decode of random blocks keeps its output", "[astc_decompress]") {
    struct Expected {
        u32 width;
        u32 height;
        bool single_partition;
        u64 hash;
    };
    const Expected expected[] = {
        {4, 4, false, 0x9c2c02444d2e8600ULL},   {5, 5, false, 0xebcf3399fca28c5cULL},
        {6, 6, false, 0x2a1ff1e3bd341e57ULL},   {8, 8, false, 0xb91715e5e839aa57ULL},
        {10, 10, false, 0xb0b79058ececc7daULL}, {12, 12, false, 0x812db3aa64d5d012ULL},
        {4, 4, true, 0x36a6abc937db2675ULL},    {6, 5, true, 0xfbf7a0d39d0f9a05ULL},
        {8, 8, true, 0x4cf96dc611e50330ULL},    {12, 10, true, 0x340db8e9b01e551dULL},
    };
    for (const Expected& e : expected) {
        const u64 hash = DecodedHash(e.width, e.height, e.single_partition);
        INFO(e.width << "x" << e.height << " single_partition=" << e.single_partition);
        CHECK(hash == e.hash);
    }
}

TEST_CASE("ASTC decode of every block mode keeps its output", "[astc_decompress]") {
    struct Expected {
        u32 width;
        u32 height;
        u64 hash;
    };
    const Expected expected[] = {
        {4, 4, 0xc3718f7483ebd08fULL},   {5, 4, 0xc8133f3a8be2edf9ULL},
        {5, 5, 0x5b90828a2ece5af9ULL},   {6, 5, 0x8bb9325a3e5da0a6ULL},
        {6, 6, 0x718c557b5e2d2afbULL},   {8, 5, 0xfd99fbe40e3dde5bULL},
        {8, 6, 0xfb45e2a49a4c943aULL},   {8, 8, 0x48b06476b864a6d6ULL},
        {10, 5, 0x18495abf228474c5ULL},  {10, 6, 0xddb61356727d909cULL},
        {10, 8, 0xf420d6c19e38571dULL},  {10, 10, 0x50a5becb20ba09cfULL},
        {12, 10, 0xd7785d5200b360f1ULL}, {12, 12, 0xb5d38859cdfd56e2ULL},
    };
    for (const Expected& e : expected) {
        const u64 hash = BlockModesHash(e.width, e.height);
        INFO(e.width << "x" << e.height);
        CHECK(hash == e.hash);
    }
}
#endif
