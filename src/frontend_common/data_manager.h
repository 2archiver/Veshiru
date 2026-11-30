// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "common/common_types.h"

namespace FrontendCommon::DataManager {

enum class DataDir {
    Saves,
    UserNand,
    SysNand,
    Mods,
    Shaders,
    Screenshots,
    Dumps,
    Sdmc,
    Logs,
};

struct DiskSpaceInfo {
    u64 capacity = 0;
    u64 free = 0;
    u64 available = 0;
};

struct DataEntry {
    std::string name;
    std::string detail;
    std::filesystem::path path;
    u64 title_id = 0;
    u64 size = 0;
    std::filesystem::file_time_type modified{};
    bool is_backup = false;
};

const std::filesystem::path GetDataDir(DataDir dir, const std::string& user_id = "");
const std::string GetDataDirString(DataDir dir, const std::string& user_id = "");

u64 ClearDir(DataDir dir, const std::string& user_id = "");
std::string ReadableBytesSize(u64 size) noexcept;

u64 DirectorySize(const std::filesystem::path& dir) noexcept;
DiskSpaceInfo GetDiskSpace(const std::filesystem::path& dir) noexcept;

u64 DataDirSize(DataDir dir, const std::string& user_id = "");
std::vector<DataEntry> ListDataDirEntries(DataDir dir, const std::string& user_id = "");
bool RemoveDataEntry(DataDir dir, const std::filesystem::path& entry_path,
                     const std::string& user_id = "");
u64 ClearSaveBackups(const std::string& user_id = "");

} // namespace FrontendCommon::DataManager
