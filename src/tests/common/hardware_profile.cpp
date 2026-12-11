// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>
#include "common/hardware_profile.h"

namespace {

constexpr u64 GiB = 1ULL << 30;
constexpr u64 MiB = 1ULL << 20;

using Settings::AnisotropyMode;
using Settings::AstcRecompression;
using Settings::PerformanceProfile;
using Settings::ResolutionSetup;
using Settings::VramUsageMode;

/// The Veshiru development laptop: i7-10750H (6 cores, 12 threads), 32 GB, GTX 1650 4 GB.
Common::HostHardware DevLaptop() {
    return {.cpu_cores = 6,
            .cpu_threads = 12,
            .ram_bytes = 32 * GiB - 300 * MiB,
            .vram_bytes = 4 * GiB - 100 * MiB,
            .gpu_vendor_id = 0x10DE,
            .gpu_integrated = false};
}

Common::HostHardware IntegratedLaptop() {
    return {.cpu_cores = 4,
            .cpu_threads = 8,
            .ram_bytes = 16 * GiB - 200 * MiB,
            .vram_bytes = 8 * GiB, // Integrated GPUs report shared memory.
            .gpu_vendor_id = 0x8086,
            .gpu_integrated = true};
}

Common::HostHardware Desktop() {
    return {.cpu_cores = 8,
            .cpu_threads = 16,
            .ram_bytes = 32 * GiB - 300 * MiB,
            .vram_bytes = 12 * GiB - 200 * MiB,
            .gpu_vendor_id = 0x10DE,
            .gpu_integrated = false};
}

} // Anonymous namespace

TEST_CASE("The GTX 1650 laptop gets the Balanced budget", "[hardware_profile]") {
    const auto hw = DevLaptop();
    const auto c = Common::ClassifyHardware(hw);
    CHECK(c.cpu == Common::HardwareTier::Mid);
    CHECK(c.gpu == Common::HardwareTier::Mid);
    CHECK(c.ram == Common::HardwareTier::High);
    CHECK(c.overall == Common::HardwareTier::Mid);
    CHECK(Common::ResolveProfile(hw, PerformanceProfile::Auto) == PerformanceProfile::Balanced);

    const auto budget = Common::PlanBudget(hw, PerformanceProfile::Auto);
    // The values the first-run profile and the recommended settings already use on this card.
    CHECK(budget.resolution == ResolutionSetup::Res1X);
    CHECK(budget.vram_usage_mode == VramUsageMode::Conservative);
    CHECK(budget.astc_recompression == AstcRecompression::Bc3);
    CHECK(budget.accelerate_astc == Settings::AstcDecodeMode::Gpu);
    CHECK(budget.max_anisotropy == AnisotropyMode::Automatic);
    CHECK(budget.vram_reserve_mib == -1);
    CHECK(budget.texture_cache_memory_limit == 0);
    CHECK(budget.nvn_sparse_spill_mib == 512);
}

TEST_CASE("An integrated GPU gets the Light budget", "[hardware_profile]") {
    const auto hw = IntegratedLaptop();
    CHECK(Common::ClassifyHardware(hw).gpu == Common::HardwareTier::Low);
    CHECK(Common::ResolveProfile(hw, PerformanceProfile::Auto) == PerformanceProfile::Light);
    const auto budget = Common::PlanBudget(hw, PerformanceProfile::Auto);
    CHECK(budget.resolution == ResolutionSetup::Res3_4X);
    CHECK(budget.vram_usage_mode == VramUsageMode::Conservative);
    CHECK(budget.astc_recompression == AstcRecompression::Bc3);
    CHECK(budget.max_anisotropy == AnisotropyMode::Default);
    CHECK(budget.nvn_sparse_spill_mib == 256);
}

TEST_CASE("A 2 GB card gets BC1", "[hardware_profile]") {
    auto hw = DevLaptop();
    hw.vram_bytes = 2 * GiB;
    CHECK(Common::ClassifyHardware(hw).gpu == Common::HardwareTier::Low);
    CHECK(Common::PlanBudget(hw, PerformanceProfile::Auto).astc_recompression ==
          AstcRecompression::Bc1);
    CHECK(Common::PlanBudget(hw, PerformanceProfile::Balanced).astc_recompression ==
          AstcRecompression::Bc1);
}

TEST_CASE("A 12 GB desktop gets the Quality budget", "[hardware_profile]") {
    const auto hw = Desktop();
    CHECK(Common::ClassifyHardware(hw).overall == Common::HardwareTier::High);
    CHECK(Common::ResolveProfile(hw, PerformanceProfile::Auto) == PerformanceProfile::Quality);
    const auto budget = Common::PlanBudget(hw, PerformanceProfile::Auto);
    CHECK(budget.resolution == ResolutionSetup::Res3_2X);
    CHECK(budget.vram_usage_mode == VramUsageMode::Aggressive);
    CHECK(budget.astc_recompression == AstcRecompression::Uncompressed);
    CHECK(budget.nvn_sparse_spill_mib == 1024);
}

TEST_CASE("Quality on a 4 GB card keeps the memory safe", "[hardware_profile]") {
    const auto budget = Common::PlanBudget(DevLaptop(), PerformanceProfile::Quality);
    CHECK(budget.resolution == ResolutionSetup::Res1X);
    CHECK(budget.vram_usage_mode == VramUsageMode::Conservative);
    CHECK(budget.astc_recompression == AstcRecompression::Bc3);
}

TEST_CASE("An 8 GB card stays on BC3 in Quality", "[hardware_profile]") {
    auto hw = Desktop();
    hw.vram_bytes = 8 * GiB - 150 * MiB;
    const auto budget = Common::PlanBudget(hw, PerformanceProfile::Quality);
    CHECK(budget.resolution == ResolutionSetup::Res3_2X);
    CHECK(budget.astc_recompression == AstcRecompression::Bc3);
}

TEST_CASE("The weakest part decides the tier", "[hardware_profile]") {
    auto hw = Desktop();
    hw.ram_bytes = 8 * GiB - 200 * MiB;
    CHECK(Common::ClassifyHardware(hw).ram == Common::HardwareTier::Low);
    CHECK(Common::ResolveProfile(hw, PerformanceProfile::Auto) == PerformanceProfile::Light);
    // The spill never takes more than 1/32 of system memory.
    CHECK(Common::PlanBudget(hw, PerformanceProfile::Auto).nvn_sparse_spill_mib == 256);

    hw = Desktop();
    hw.cpu_cores = 2;
    hw.cpu_threads = 4;
    CHECK(Common::ClassifyHardware(hw).cpu == Common::HardwareTier::Low);
}

TEST_CASE("Unknown hardware counts as mid", "[hardware_profile]") {
    const Common::HostHardware hw{};
    CHECK(Common::ClassifyHardware(hw).overall == Common::HardwareTier::Mid);
    const auto budget = Common::PlanBudget(hw, PerformanceProfile::Auto);
    CHECK(budget.resolution == ResolutionSetup::Res1X);
    CHECK(budget.nvn_sparse_spill_mib == 512);

    auto threads_only = Common::HostHardware{};
    threads_only.cpu_threads = 16;
    CHECK(Common::ClassifyHardware(threads_only).cpu == Common::HardwareTier::High);
}

TEST_CASE("The fingerprint follows hardware and profile", "[hardware_profile]") {
    const auto hw = DevLaptop();
    const auto auto_print = Common::HardwareFingerprint(hw, PerformanceProfile::Auto);
    CHECK(auto_print == "Auto|6|12|32|3996|4318|dgpu");
    CHECK(auto_print != Common::HardwareFingerprint(hw, PerformanceProfile::Light));

    auto more_ram = hw;
    more_ram.ram_bytes += 100 * MiB; // A boot-to-boot wobble is no change.
    CHECK(Common::HardwareFingerprint(more_ram, PerformanceProfile::Auto) == auto_print);

    auto new_gpu = hw;
    new_gpu.vram_bytes = 8 * GiB;
    CHECK(Common::HardwareFingerprint(new_gpu, PerformanceProfile::Auto) != auto_print);
}

TEST_CASE("The description names the budget", "[hardware_profile]") {
    const auto hw = DevLaptop();
    const auto text = Common::DescribeBudget(hw, Common::PlanBudget(hw, PerformanceProfile::Auto));
    CHECK(text.find("6C/12T (mid)") != std::string::npos);
    CHECK(text.find("resolution Res1X") != std::string::npos);
    CHECK(text.find("ASTC Bc3") != std::string::npos);
}
