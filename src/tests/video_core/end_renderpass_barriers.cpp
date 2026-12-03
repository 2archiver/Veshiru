// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>

#include <catch2/catch_test_macros.hpp>

#include "video_core/renderer_vulkan/end_renderpass_barriers.h"

namespace {

constexpr VkImageSubresourceRange MakeRange(VkImageAspectFlags aspect) {
    return VkImageSubresourceRange{
        .aspectMask = aspect,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = 1,
    };
}

constexpr VkAccessFlags ShaderAccess = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
constexpr VkAccessFlags ColorAccess =
    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
constexpr VkAccessFlags DepthAccess =
    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
constexpr VkPipelineStageFlags FragmentTestStages =
    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;

} // namespace

TEST_CASE("End-of-render-pass barriers are scoped to each attachment's aspect",
          "[video_core][end_renderpass_barriers]") {
    std::array<VkImage, 9> images{};
    std::array<VkImageSubresourceRange, 9> ranges{};

    SECTION("a color-only pass waits on color output only") {
        ranges[0] = MakeRange(VK_IMAGE_ASPECT_COLOR_BIT);
        const auto barriers = Vulkan::BuildEndRenderPassBarriers(1, images, ranges);
        REQUIRE(barriers.count == 1);
        CHECK(barriers.src_stages == VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        const VkImageMemoryBarrier& barrier = barriers.barriers[0];
        CHECK(barrier.srcAccessMask == VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        CHECK(barrier.dstAccessMask == (ShaderAccess | ColorAccess));
        CHECK(barrier.oldLayout == VK_IMAGE_LAYOUT_GENERAL);
        CHECK(barrier.newLayout == VK_IMAGE_LAYOUT_GENERAL);
        CHECK(barrier.srcQueueFamilyIndex == VK_QUEUE_FAMILY_IGNORED);
        CHECK(barrier.dstQueueFamilyIndex == VK_QUEUE_FAMILY_IGNORED);
        CHECK(barrier.image == images[0]);
        CHECK(barrier.subresourceRange.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT);
    }

    SECTION("a depth-only pass waits on the fragment tests only") {
        ranges[0] = MakeRange(VK_IMAGE_ASPECT_DEPTH_BIT);
        const auto barriers = Vulkan::BuildEndRenderPassBarriers(1, images, ranges);
        REQUIRE(barriers.count == 1);
        CHECK(barriers.src_stages == FragmentTestStages);
        const VkImageMemoryBarrier& barrier = barriers.barriers[0];
        CHECK(barrier.srcAccessMask == VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        CHECK(barrier.dstAccessMask == (ShaderAccess | DepthAccess));
    }

    SECTION("a pass with both takes the union") {
        ranges[0] = MakeRange(VK_IMAGE_ASPECT_COLOR_BIT);
        ranges[1] = MakeRange(VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
        const auto barriers = Vulkan::BuildEndRenderPassBarriers(2, images, ranges);
        REQUIRE(barriers.count == 2);
        CHECK(barriers.src_stages ==
              (FragmentTestStages | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT));
        CHECK(barriers.barriers[0].dstAccessMask == (ShaderAccess | ColorAccess));
        CHECK(barriers.barriers[1].dstAccessMask == (ShaderAccess | DepthAccess));
        // The second attachment's range is the one in its barrier.
        CHECK(barriers.barriers[1].subresourceRange.aspectMask ==
              (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT));
    }

    SECTION("an aspect that is neither keeps the full dependency") {
        ranges[0] = MakeRange(VK_IMAGE_ASPECT_PLANE_0_BIT);
        const auto barriers = Vulkan::BuildEndRenderPassBarriers(1, images, ranges);
        REQUIRE(barriers.count == 1);
        CHECK(barriers.src_stages ==
              (FragmentTestStages | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT));
        CHECK(barriers.barriers[0].srcAccessMask ==
              (VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
               VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT));
        CHECK(barriers.barriers[0].dstAccessMask == (ShaderAccess | ColorAccess | DepthAccess));
    }

    SECTION("more images than barriers are clamped") {
        for (auto& range : ranges) {
            range = MakeRange(VK_IMAGE_ASPECT_COLOR_BIT);
        }
        const auto barriers = Vulkan::BuildEndRenderPassBarriers(12, images, ranges);
        CHECK(barriers.count == 9);
        const auto none = Vulkan::BuildEndRenderPassBarriers(0, images, ranges);
        CHECK(none.count == 0);
        CHECK(none.src_stages == 0);
    }
}
