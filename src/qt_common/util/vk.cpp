// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <thread>
#include <utility>
#include <vector>

#include "qt_common/qt_common.h"

#include "common/dynamic_library.h"
#include "common/logging.h"
#ifdef ARCHITECTURE_x86_64
#include "common/cpu_features.h"
#endif
#include "common/memory_detect.h"
#include "common/settings.h"
#include "qt_common/util/vk.h"
#include "video_core/fsr4_support.h"
#include "video_core/texture_cache/memory_limits.h"
#include "video_core/vulkan_common/vulkan_device.h"
#include "video_core/vulkan_common/vulkan_instance.h"
#include "video_core/vulkan_common/vulkan_library.h"
#include "video_core/vulkan_common/vulkan_surface.h"
#include "video_core/vulkan_common/vulkan_wrapper.h"
#include "vulkan/vulkan_core.h"

class QWindow;

namespace VkDeviceInfo {
Record::Record(std::string_view name_, const std::vector<VkPresentModeKHR>& vsync_modes_,
               bool has_broken_compute_, bool fsr4_capable_, u64 device_local_memory_,
               u64 max_device_memory_)
    : name{name_}, vsync_support{vsync_modes_}, has_broken_compute{has_broken_compute_},
      fsr4_capable{fsr4_capable_}, device_local_memory{device_local_memory_},
      max_device_memory{max_device_memory_ != 0 ? max_device_memory_ : device_local_memory_} {}

Record::~Record() = default;

void PopulateRecords(std::vector<Record>& records, QWindow* window) try {
    using namespace Vulkan;

    // Create a test window with a Vulkan surface type for checking present modes.
    QWindow test_window(window);
    test_window.setSurfaceType(QWindow::VulkanSurface);
    test_window.create();
    auto wsi = QtCommon::GetWindowSystemInfo(&test_window);

    vk::InstanceDispatch dld;
    const auto library = OpenLibrary();
    const vk::Instance instance = CreateInstance(*library, dld, VK_API_VERSION_1_1, wsi.type);
    const std::vector<VkPhysicalDevice> physical_devices = instance.EnumeratePhysicalDevices();
    vk::SurfaceKHR surface = CreateSurface(instance, wsi);

    records.clear();
    records.reserve(physical_devices.size());
    for (const VkPhysicalDevice device : physical_devices) {
        const auto physical_device = vk::PhysicalDevice(device, dld);
        std::string name = physical_device.GetProperties().deviceName;

        const std::vector<VkPresentModeKHR> present_modes =
            physical_device.GetSurfacePresentModesKHR(*surface);

        VkPhysicalDeviceDriverProperties driver_properties{};
        driver_properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
        driver_properties.pNext = nullptr;
        VkPhysicalDeviceProperties2 properties{};
        properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2_KHR;
        properties.pNext = &driver_properties;
        dld.vkGetPhysicalDeviceProperties2(physical_device, &properties);

        const auto driverID = driver_properties.driverID;

        bool has_broken_compute{
            Vulkan::Device::CheckBrokenCompute(driverID, properties.properties.driverVersion)};

#if defined(__linux__) && !defined(__ANDROID__)
        VkPhysicalDeviceShaderIntegerDotProductProperties dot_properties{};
        dot_properties.sType =
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_INTEGER_DOT_PRODUCT_PROPERTIES;
        if (properties.properties.apiVersion >= VK_API_VERSION_1_3) {
            VkPhysicalDeviceProperties2 dot_query{};
            dot_query.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
            dot_query.pNext = &dot_properties;
            dld.vkGetPhysicalDeviceProperties2(physical_device, &dot_query);
        }
        const bool fsr4_capable = VideoCommon::IsFsr4PortGpu(
            properties.properties.vendorID, properties.properties.deviceID,
            driverID == VK_DRIVER_ID_MESA_RADV,
            dot_properties.integerDotProduct4x8BitPackedMixedSignednessAccelerated != VK_FALSE);
#else
        const bool fsr4_capable = VideoCommon::IsFsr4CapableGpu(
            properties.properties.vendorID, driverID == VK_DRIVER_ID_AMD_PROPRIETARY, name);
#endif

        std::string driver_string = Vulkan::vk::GetDriverName(driver_properties);

        if (driver_string.empty())
            driver_string = "Unknown";

        name = fmt::format("{} ({})", name, driver_string);

        // Size discrete GPUs from their largest device-local heap, and integrated/unified GPUs
        // from their combined UMA + shared unified memory pool scaled by host RAM so APUs with a
        // 512/2048 MiB BIOS UMA carveout or 24-128 GiB unified RAM are never locked to 2-4 GiB.
        u64 device_local_memory{};
        u64 shared_memory{};
        const auto memory = physical_device.GetMemoryProperties().memoryProperties;
        for (u32 heap = 0; heap < memory.memoryHeapCount; ++heap) {
            const u64 heap_size = memory.memoryHeaps[heap].size;
            if ((memory.memoryHeaps[heap].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0) {
                device_local_memory = (std::max<u64>)(device_local_memory, heap_size);
            } else if (shared_memory <= ~u64{0} - heap_size) {
                shared_memory += heap_size;
            }
        }
        u64 max_device_memory = device_local_memory;
        if (properties.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
            const u64 host_ram = Common::GetMemInfo().TotalPhysicalMemory;
            const bool aggressive =
                Settings::values.vram_usage_mode.GetValue() == Settings::VramUsageMode::Aggressive;
            max_device_memory = VideoCommon::TextureCacheMemory::ResolveIntegratedGpuMemory(
                host_ram, device_local_memory, shared_memory, 0, true);
            device_local_memory = VideoCommon::TextureCacheMemory::ResolveIntegratedGpuMemory(
                host_ram, device_local_memory, shared_memory, 0, aggressive);
        }

        VkDeviceInfo::Record record(name, present_modes, has_broken_compute, fsr4_capable,
                                    device_local_memory, max_device_memory);
        record.capabilities.vendor_id = properties.properties.vendorID;
        record.capabilities.driver_id = static_cast<u32>(driverID);
        record.capabilities.integrated =
            properties.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
        for (const VkExtensionProperties& extension :
             physical_device.EnumerateDeviceExtensionProperties()) {
            record.capabilities.extensions.emplace_back(extension.extensionName);
        }
        records.push_back(record);
    }
} catch (const Vulkan::vk::Exception& exception) {
    LOG_ERROR(Frontend, "Failed to enumerate devices with error: {}", exception.what());
}

Common::HostHardware HostHardwareFor(const std::vector<Record>& records, std::size_t device_index) {
    Common::HostHardware hardware;
    hardware.cpu_threads = std::thread::hardware_concurrency();
#ifdef ARCHITECTURE_x86_64
    hardware.cpu_cores = static_cast<u32>((std::max)(Common::GetProcessorCount().value_or(0), 0));
#endif
    hardware.ram_bytes = Common::GetMemInfo().TotalPhysicalMemory;
    if (device_index < records.size()) {
        const Record& device = records[device_index];
        hardware.vram_bytes = device.device_local_memory;
        hardware.gpu_vendor_id = device.capabilities.vendor_id;
        hardware.gpu_integrated = device.capabilities.integrated;
    }
    return hardware;
}

} // namespace VkDeviceInfo
