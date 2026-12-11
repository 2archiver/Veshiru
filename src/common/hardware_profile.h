// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

#include "common/common_types.h"
#include "common/settings_enums.h"

namespace Common {

/// What the host offers the emulator. Zero means unknown.
struct HostHardware {
    u32 cpu_cores = 0;   ///< Physical cores.
    u32 cpu_threads = 0; ///< Logical processors.
    u64 ram_bytes = 0;
    u64 vram_bytes = 0; ///< Device-local memory of the GPU in use.
    u32 gpu_vendor_id = 0;
    bool gpu_integrated = false;
};

enum class HardwareTier : u8 { Low, Mid, High };

struct HardwareClass {
    HardwareTier cpu;
    HardwareTier gpu;
    HardwareTier ram;
    HardwareTier overall; ///< The weakest of the three.
};

/// Concrete values a performance profile sets.
struct HardwareBudget {
    HardwareClass hardware;
    Settings::ResolutionSetup resolution;
    Settings::VramUsageMode vram_usage_mode;
    Settings::AstcRecompression astc_recompression;
    Settings::AstcDecodeMode accelerate_astc;
    Settings::AnisotropyMode max_anisotropy;
    s32 vram_reserve_mib;           ///< -1: automatic.
    u32 texture_cache_memory_limit; ///< MiB, 0: automatic.
    s32 nvn_sparse_spill_mib;       ///< System memory the sparse page pool may spill into.
};

std::string_view HardwareTierName(HardwareTier tier);

HardwareClass ClassifyHardware(const HostHardware& hw);

/// The budget for the hardware. Auto picks Light, Balanced or Quality from the weakest part.
/// Manual has no budget: callers leave the settings alone.
HardwareBudget PlanBudget(const HostHardware& hw, Settings::PerformanceProfile profile);

/// The profile Auto resolves to on this hardware.
Settings::PerformanceProfile ResolveProfile(const HostHardware& hw,
                                            Settings::PerformanceProfile profile);

/// Identifies the hardware and profile a budget was applied for, so it is applied again only
/// when one of them changes (a new GPU, more RAM, another profile).
std::string HardwareFingerprint(const HostHardware& hw, Settings::PerformanceProfile profile);

/// One line for the log and the settings tooltip.
std::string DescribeBudget(const HostHardware& hw, const HardwareBudget& budget);

} // namespace Common
