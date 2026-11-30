// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Lichii Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "common/common_types.h"

namespace Common::FS::SaveImport {

struct FoundSave {
    std::string emulator;
    // Empty when the emulator has no readable profile name for this save folder.
    std::string profile;
    // 32 uppercase hex characters for Eden-family emulators, or the save index for Ryujinx.
    std::string user_id;
    bool device = false;
    std::filesystem::path path;
    std::filesystem::file_time_type modified{};
    u64 size = 0;
};

// Format a 16-byte account UUID the way SaveDataFactory::GetUserGameSaveDataRoot names its folder.
std::string UserFolderName(const std::array<u8, 16>& user_id);

// Find saves for `title_id` under `root`, which may be an Eden-family data root, its `nand`
// folder, a portable root with `user/nand`, a Ryujinx root, or a direct save/profile folder.
std::vector<FoundSave> FindSaves(const std::filesystem::path& root, std::string_view emulator,
                                 u64 title_id);

// Find saves for `title_id` across known Switch emulator data folders on this machine, including
// Veshiru's own other profile folders and save backups.
std::vector<FoundSave> FindKnownSaves(u64 title_id);

// Copy `source` into `destination`. An existing non-empty `destination` is moved beside itself as
// `<destination>.backup-YYYYMMDD-HHMMSS` before copying, and put back if the copy fails.
bool ImportSave(const std::filesystem::path& source, const std::filesystem::path& destination);

// Whether `path` is a `<16-hex>.backup-*` save backup directory created by ImportSave.
bool IsSaveBackupPath(const std::filesystem::path& path);

// Delete a save backup directory created by ImportSave. Refuses paths that do not match
// IsSaveBackupPath.
bool DeleteSaveBackup(const std::filesystem::path& backup_path);

} // namespace Common::FS::SaveImport
