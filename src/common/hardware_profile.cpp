// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>

#include "common/hardware_profile.h"

namespace Common {

namespace {

constexpr u64 GiB = 1ULL << 30;
constexpr u64 MiB = 1ULL << 20;

HardwareTier Weakest(HardwareTier a, HardwareTier b) {
    return static_cast<u8>(a) < static_cast<u8>(b) ? a : b;
}

HardwareTier ClassifyGpu(const HostHardware& hw) {
    if (hw.gpu_integrated) {
        return HardwareTier::Low;
    }
    if (hw.vram_bytes == 0) {
        return HardwareTier::Mid;
    }
    // Drivers report a little under the marketed size, so the cuts sit below 3, 6 and 8 GB.
    if (hw.vram_bytes < 3 * GiB - 256 * MiB) {
        return HardwareTier::Low;
    }
    if (hw.vram_bytes < 6 * GiB - 256 * MiB) {
        return HardwareTier::Mid;
    }
    return HardwareTier::High;
}

HardwareTier ClassifyCpu(const HostHardware& hw) {
    const u32 cores = hw.cpu_cores != 0 ? hw.cpu_cores : hw.cpu_threads / 2;
    if (cores == 0) {
        return HardwareTier::Mid;
    }
    if (cores < 4) {
        return HardwareTier::Low;
    }
    if (cores < 8) {
        return HardwareTier::Mid;
    }
    return HardwareTier::High;
}

HardwareTier ClassifyRam(const HostHardware& hw) {
    if (hw.ram_bytes == 0) {
        return HardwareTier::Mid;
    }
    // Hosts report a little less than the installed memory (16 GB reads as about 15.8 GiB).
    if (hw.ram_bytes < 10 * GiB) {
        return HardwareTier::Low;
    }
    if (hw.ram_bytes < 20 * GiB) {
        return HardwareTier::Mid;
    }
    return HardwareTier::High;
}

s32 SparseSpillMib(const HostHardware& hw, Settings::PerformanceProfile profile) {
    s32 spill = 512;
    switch (profile) {
    case Settings::PerformanceProfile::Light:
        spill = 256;
        break;
    case Settings::PerformanceProfile::Quality:
        spill = hw.ram_bytes >= 28 * GiB ? 1024 : 512;
        break;
    default:
        break;
    }
    if (hw.ram_bytes != 0) {
        // Never more than 1/32 of the installed memory (rounded to whole GiB, as hosts report a
        // little less), never less than 128 MiB.
        const u64 ram_gib = (hw.ram_bytes + GiB / 2) / GiB;
        const s32 ram_cap = static_cast<s32>(std::max<u64>(ram_gib * 1024 / 32, 128));
        spill = std::min(spill, ram_cap);
    }
    return spill;
}

} // Anonymous namespace

std::string_view HardwareTierName(HardwareTier tier) {
    switch (tier) {
    case HardwareTier::Low:
        return "low";
    case HardwareTier::Mid:
        return "mid";
    case HardwareTier::High:
        return "high";
    }
    return "mid";
}

HardwareClass ClassifyHardware(const HostHardware& hw) {
    HardwareClass result{};
    result.cpu = ClassifyCpu(hw);
    result.gpu = ClassifyGpu(hw);
    result.ram = ClassifyRam(hw);
    result.overall = Weakest(Weakest(result.cpu, result.gpu), result.ram);
    return result;
}

Settings::PerformanceProfile ResolveProfile(const HostHardware& hw,
                                            Settings::PerformanceProfile profile) {
    if (profile != Settings::PerformanceProfile::Auto) {
        return profile;
    }
    switch (ClassifyHardware(hw).overall) {
    case HardwareTier::Low:
        return Settings::PerformanceProfile::Light;
    case HardwareTier::Mid:
        return Settings::PerformanceProfile::Balanced;
    case HardwareTier::High:
        return Settings::PerformanceProfile::Quality;
    }
    return Settings::PerformanceProfile::Balanced;
}

HardwareBudget PlanBudget(const HostHardware& hw, Settings::PerformanceProfile requested) {
    using namespace Settings;
    const PerformanceProfile profile = ResolveProfile(hw, requested);
    const bool small_vram = hw.vram_bytes != 0 && hw.vram_bytes < 3 * GiB - 256 * MiB;
    const bool large_vram = hw.vram_bytes >= 8 * GiB - 256 * MiB && !hw.gpu_integrated;
    const bool huge_vram = hw.vram_bytes >= 12 * GiB - 256 * MiB && !hw.gpu_integrated;

    HardwareBudget budget{};
    budget.hardware = ClassifyHardware(hw);
    budget.vram_reserve_mib = -1;
    budget.texture_cache_memory_limit = 0;
    budget.accelerate_astc = AstcDecodeMode::Gpu;
    budget.nvn_sparse_spill_mib = SparseSpillMib(hw, profile);

    switch (profile) {
    case PerformanceProfile::Light:
        budget.resolution = ResolutionSetup::Res3_4X;
        budget.vram_usage_mode = VramUsageMode::Conservative;
        // BC1 holds no alpha and is half the size of BC3; it is only worth the
        // artefacts when the card cannot hold BC3 textures.
        budget.astc_recompression = small_vram ? AstcRecompression::Bc1 : AstcRecompression::Bc3;
        budget.max_anisotropy = AnisotropyMode::Default;
        break;
    case PerformanceProfile::Quality:
        budget.resolution = large_vram ? ResolutionSetup::Res3_2X : ResolutionSetup::Res1X;
        budget.vram_usage_mode =
            large_vram ? VramUsageMode::Aggressive : VramUsageMode::Conservative;
        // RGBA8 is four times BC3: Mario Kart World filled 7.3-7.8 GB of an 8 GB card with it.
        budget.astc_recompression =
            huge_vram ? AstcRecompression::Uncompressed : AstcRecompression::Bc3;
        budget.max_anisotropy = AnisotropyMode::Automatic;
        break;
    case PerformanceProfile::Balanced:
    default:
        budget.resolution = ResolutionSetup::Res1X;
        budget.vram_usage_mode = VramUsageMode::Conservative;
        budget.astc_recompression = small_vram ? AstcRecompression::Bc1 : AstcRecompression::Bc3;
        budget.max_anisotropy = AnisotropyMode::Automatic;
        break;
    }
    return budget;
}

std::string HardwareFingerprint(const HostHardware& hw, Settings::PerformanceProfile profile) {
    std::string out{Settings::CanonicalizeEnum(profile)};
    out += '|' + std::to_string(hw.cpu_cores);
    out += '|' + std::to_string(hw.cpu_threads);
    // Whole GiB, so the few MiB a host's report moves between boots do not count as a change.
    out += '|' + std::to_string((hw.ram_bytes + GiB / 2) / GiB);
    out += '|' + std::to_string(hw.vram_bytes / MiB);
    out += '|' + std::to_string(hw.gpu_vendor_id);
    out += hw.gpu_integrated ? "|igpu" : "|dgpu";
    return out;
}

std::string DescribeBudget(const HostHardware& hw, const HardwareBudget& budget) {
    const auto& c = budget.hardware;
    std::string out;
    out += std::to_string(hw.cpu_cores) + "C/" + std::to_string(hw.cpu_threads) + "T (";
    out += HardwareTierName(c.cpu);
    out += "), " + std::to_string((hw.ram_bytes + GiB / 2) / GiB) + " GiB RAM (";
    out += HardwareTierName(c.ram);
    out += "), " + std::to_string(hw.vram_bytes / MiB) + " MiB VRAM";
    out += hw.gpu_integrated ? " integrated (" : " (";
    out += HardwareTierName(c.gpu);
    out += ") -> resolution ";
    out += Settings::CanonicalizeEnum(budget.resolution);
    out += ", VRAM ";
    out += Settings::CanonicalizeEnum(budget.vram_usage_mode);
    out += ", ASTC ";
    out += Settings::CanonicalizeEnum(budget.astc_recompression);
    out += ", anisotropy ";
    out += Settings::CanonicalizeEnum(budget.max_anisotropy);
    out += ", sparse spill " + std::to_string(budget.nvn_sparse_spill_mib) + " MiB";
    return out;
}

} // namespace Common
