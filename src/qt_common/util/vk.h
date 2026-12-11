// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <vector>
#include "common/common_types.h"
#include "common/hardware_profile.h"
#include "common/settings_enums.h"
#include "vulkan/vulkan_core.h"

static const std::vector<VkPresentModeKHR> default_present_modes{VK_PRESENT_MODE_IMMEDIATE_KHR,
                                                                 VK_PRESENT_MODE_FIFO_KHR};

// Converts a setting to a present mode (or vice versa)
static inline constexpr VkPresentModeKHR VSyncSettingToMode(Settings::VSyncMode mode) {
    switch (mode) {
    case Settings::VSyncMode::Immediate:
        return VK_PRESENT_MODE_IMMEDIATE_KHR;
    case Settings::VSyncMode::Mailbox:
        return VK_PRESENT_MODE_MAILBOX_KHR;
    case Settings::VSyncMode::Fifo:
        return VK_PRESENT_MODE_FIFO_KHR;
    case Settings::VSyncMode::FifoRelaxed:
        return VK_PRESENT_MODE_FIFO_RELAXED_KHR;
    default:
        return VK_PRESENT_MODE_FIFO_KHR;
    }
}

static inline constexpr Settings::VSyncMode PresentModeToSetting(VkPresentModeKHR mode) {
    switch (mode) {
    case VK_PRESENT_MODE_IMMEDIATE_KHR:
        return Settings::VSyncMode::Immediate;
    case VK_PRESENT_MODE_MAILBOX_KHR:
        return Settings::VSyncMode::Mailbox;
    case VK_PRESENT_MODE_FIFO_KHR:
        return Settings::VSyncMode::Fifo;
    case VK_PRESENT_MODE_FIFO_RELAXED_KHR:
        return Settings::VSyncMode::FifoRelaxed;
    default:
        return Settings::VSyncMode::Fifo;
    }
}

class QWindow;

namespace Settings {
enum class VSyncMode : u32;
}

namespace VkDeviceInfo {
// Short class to record Vulkan driver information for configuration purposes
/// What the configuration UI needs to know about a device's vendor and driver.
struct Capabilities {
    u32 vendor_id{};                    ///< VkPhysicalDeviceProperties::vendorID
    u32 driver_id{};                    ///< VkDriverId, 0 when unknown
    bool integrated{};                  ///< VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU
    std::vector<std::string> extensions; ///< Device extension names

    [[nodiscard]] bool HasExtension(std::string_view extension) const {
        for (const auto& name : extensions) {
            if (name == extension) {
                return true;
            }
        }
        return false;
    }
};

class Record {
public:
    explicit Record(std::string_view name, const std::vector<VkPresentModeKHR>& vsync_modes,
                    bool has_broken_compute, bool fsr4_capable, u64 device_local_memory,
                    u64 max_device_memory = 0);
    ~Record();

    const std::string name;
    const std::vector<VkPresentModeKHR> vsync_support;
    const bool has_broken_compute;
    const bool fsr4_capable; ///< VideoCommon::IsFsr4CapableGpu, IsFsr4PortGpu on Linux
    const u64 device_local_memory; ///< Default GPU memory budget in bytes, 0 if unknown
    const u64 max_device_memory;   ///< Maximum selectable GPU/unified memory ceiling in bytes
    /// Vendor, driver and extension names, filled by PopulateRecords for the configuration UI.
    Capabilities capabilities;
};

// TODO(crueter): Port some configure_graphics.cpp stuff
void PopulateRecords(std::vector<Record>& records, QWindow* window);

/// The host's cores, RAM and the memory of records[device_index] (unknown past the list), for the
/// performance profile.
Common::HostHardware HostHardwareFor(const std::vector<Record>& records, std::size_t device_index);
} // namespace VkDeviceInfo
