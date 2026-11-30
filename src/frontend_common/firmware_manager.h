// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "common/common_types.h"
#include "core/core.h"
#include "core/file_sys/common_funcs.h"
#include "core/file_sys/nca_metadata.h"
#include "core/file_sys/content_archive.h"
#include "core/file_sys/registered_cache.h"
#include "core/hle/service/filesystem/filesystem.h"
#include <algorithm>
#include <array>
#include <optional>
#include <utility>
#include <core/hle/service/am/frontend/applet_mii_edit.h>
#include <string>
#include <string_view>

#include "core/hle/result.h"
#include "core/hle/service/set/settings_types.h"
#include "core/hle/service/set/system_settings_server.h"

namespace FirmwareManager {

static constexpr std::array<u64, 1> FIRMWARE_REQUIRED_GAMES = {
    0x0100152000022000ULL, // MK8DX
};

enum KeyInstallResult {
    Success,
    InvalidDir,
    ErrorFailedCopy,
    ErrorWrongFilename,
    ErrorFailedInit,
};

/**
 * @brief Installs any arbitrary set of keys for the emulator.
 * @param location Where the keys are located.
 * @param expected_extension What extension the file should have.
 * @return A result code for the operation.
 */
KeyInstallResult InstallKeys(std::string location, std::string expected_extension);

/**
 * \brief Check if the specified program requires firmware to run properly.
 * It is the responsibility of the frontend to properly expose this to the user.
 * \param program_id The program ID to check.
 * \return Whether or not the program requires firmware to run properly.
 */
inline constexpr bool GameRequiresFirmware(u64 program_id)
{
    return std::find(FIRMWARE_REQUIRED_GAMES.begin(), FIRMWARE_REQUIRED_GAMES.end(), program_id)
           != FIRMWARE_REQUIRED_GAMES.end();
}

enum FirmwareCheckResult {
    FirmwareGood,
    ErrorFirmwareMissing,
    ErrorFirmwareCorrupted,
};

namespace Detail {

constexpr u64 MiiEditAppletId = static_cast<u64>(Service::AM::AppletProgramId::MiiEdit);
constexpr u64 QLaunchAppletId = static_cast<u64>(Service::AM::AppletProgramId::QLaunch);
constexpr u64 SystemVersionDataId = 0x0100000000000809;

// Switch 1 firmware carries the Switch 1 system title ids; Switch 2 firmware ships the same
// inventory with the platform byte set to 0x04. The Mii Edit applet (the historical marker),
// the HOME applet and the SystemVersion archive are looked up under both ids.
constexpr std::array<std::pair<u64, FileSys::ContentRecordType>, 3> FirmwareMarkers{{
    {MiiEditAppletId, FileSys::ContentRecordType::Program},
    {QLaunchAppletId, FileSys::ContentRecordType::Program},
    {SystemVersionDataId, FileSys::ContentRecordType::Data},
}};

} // namespace Detail

/// Which consoles' system inventory the installed firmware carries.
enum class FirmwarePlatform : u8 {
    None,
    Switch1,
    Switch2,
    Both,
};

/// @brief Names the platform for display: "Switch 1", "Switch 2", "Switch 1 and Switch 2", or
/// empty when no firmware title is catalogued.
inline std::string_view GetFirmwarePlatformName(FirmwarePlatform platform) {
    switch (platform) {
    case FirmwarePlatform::Switch1:
        return "Switch 1";
    case FirmwarePlatform::Switch2:
        return "Switch 2";
    case FirmwarePlatform::Both:
        return "Switch 1 and Switch 2";
    case FirmwarePlatform::None:
        break;
    }
    return {};
}

/// @brief The console a title id's platform byte names: 0x01 Switch 1, 0x04 Switch 2. A firmware
/// package's plaintext meta (.cnmt) files carry title ids, so this needs no keys.
constexpr FirmwarePlatform GetTitlePlatform(u64 title_id) {
    switch (title_id >> 56) {
    case 0x01:
        return FirmwarePlatform::Switch1;
    case 0x04:
        return FirmwarePlatform::Switch2;
    default:
        return FirmwarePlatform::None;
    }
}

/// @brief A system title id (0x01.. or 0x04.. platform byte, nothing in between) as it stands
/// little-endian anywhere in a decrypted NCA header, with its offset. A header the reader
/// rejects that still holds one was decrypted with the right key: only its layout is new.
inline std::optional<std::pair<size_t, u64>> FindSystemTitleIdInHeader(const u8* data,
                                                                        size_t size) {
    for (size_t offset = 0; offset + sizeof(u64) <= size; ++offset) {
        u64 value = 0;
        for (size_t i = 0; i < sizeof(u64); ++i) {
            value |= static_cast<u64>(data[offset + i]) << (8 * i);
        }
        const bool system_title = GetTitlePlatform(value) != FirmwarePlatform::None &&
                                  (value & 0x00FFFFFF00000000ULL) == 0 &&
                                  (value & 0xFFFFFFFFULL) != 0;
        if (system_title) {
            return std::make_pair(offset, value);
        }
    }
    return std::nullopt;
}

/// @brief Tells a Switch 1 firmware from a Switch 2 one by the platform byte of the system
/// titles that are catalogued.
/// @param system The system whose system NAND contents to inspect.
/// @return The platform(s) whose presence markers are registered.
inline FirmwarePlatform GetFirmwarePlatform(Core::System &system) {
    auto bis_system = system.GetFileSystemController().GetSystemNANDContents();
    if (!bis_system) {
        return FirmwarePlatform::None;
    }

    bool switch1 = false;
    bool switch2 = false;
    for (const auto& [title_id, record_type] : Detail::FirmwareMarkers) {
        switch1 |= bis_system->HasEntry(title_id, record_type);
        switch2 |= bis_system->HasEntry(FileSys::ToSwitch2SystemTitleId(title_id), record_type);
    }

    if (switch1 && switch2) {
        return FirmwarePlatform::Both;
    }
    if (switch1) {
        return FirmwarePlatform::Switch1;
    }
    if (switch2) {
        return FirmwarePlatform::Switch2;
    }
    return FirmwarePlatform::None;
}

/// @brief Checks for installed firmware within the system.
/// @param system The system to check for firmware.
/// @return Whether or not the system has installed firmware.
inline bool CheckFirmwarePresence(Core::System &system)
{
    auto bis_system = system.GetFileSystemController().GetSystemNANDContents();
    if (!bis_system) {
        return false;
    }

    for (const auto& [title_id, record_type] : Detail::FirmwareMarkers) {
        if (bis_system->HasEntry(title_id, record_type) ||
            bis_system->HasEntry(FileSys::ToSwitch2SystemTitleId(title_id), record_type)) {
            return true;
        }
    }

    return false;
}

/**
 * \brief Verifies if firmware is properly installed and is in the correct version range.
 * \param system The system to check firmware on.
 * \return A result code defining the status of the system's firmware.
 */
FirmwareCheckResult VerifyFirmware(Core::System &system);

/**
 * @brief Get the currently installed firmware version.
 * @param system The system to check firmware on.
 * @return A pair of the firmware version format and result code.
 */
inline std::pair<Service::Set::FirmwareVersionFormat, Result> GetFirmwareVersion(Core::System &system)
{
    Service::Set::FirmwareVersionFormat firmware_data{};
    const auto result
        = Service::Set::GetFirmwareVersionImpl(firmware_data,
                                               system,
                                               Service::Set::GetFirmwareVersionType::Version2);

    return {firmware_data, result};
}

// TODO(crueter): GET AS STRING
}
