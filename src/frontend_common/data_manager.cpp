// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "frontend_common/data_manager.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string_view>
#include <system_error>

#include <fmt/format.h>

#include "common/assert.h"
#include "common/fs/path_util.h"
#include "common/fs/save_import.h"

namespace FrontendCommon::DataManager {

namespace fs = std::filesystem;

namespace {

std::optional<u64> ParseHexTitleId(std::string_view text) {
    if (text.size() != 16) {
        return std::nullopt;
    }
    u64 value = 0;
    for (const char ch : text) {
        const auto uch = static_cast<unsigned char>(ch);
        if (!std::isxdigit(uch)) {
            return std::nullopt;
        }
        u64 nibble = 0;
        if (ch >= '0' && ch <= '9') {
            nibble = static_cast<u64>(ch - '0');
        } else if (ch >= 'a' && ch <= 'f') {
            nibble = static_cast<u64>(ch - 'a' + 10);
        } else {
            nibble = static_cast<u64>(ch - 'A' + 10);
        }
        value = (value << 4) | nibble;
    }
    return value;
}

struct EntryMetrics {
    u64 size = 0;
    fs::file_time_type modified{};
    bool has_files = false;
};

EntryMetrics MeasurePath(const fs::path& path) noexcept {
    EntryMetrics metrics;
    std::error_code ec;
    if (fs::is_regular_file(path, ec) && !ec) {
        const auto file_size = fs::file_size(path, ec);
        if (!ec) {
            metrics.size = file_size;
        }
        const auto mod_time = fs::last_write_time(path, ec);
        if (!ec) {
            metrics.modified = mod_time;
        }
        metrics.has_files = true;
        return metrics;
    }
    if (!fs::is_directory(path, ec) || ec) {
        return metrics;
    }
    const auto dir_time = fs::last_write_time(path, ec);
    if (!ec) {
        metrics.modified = dir_time;
    }
    for (fs::recursive_directory_iterator it{path, fs::directory_options::skip_permission_denied,
                                             ec},
         end;
         !ec && it != end; it.increment(ec)) {
        std::error_code entry_ec;
        if (!it->is_regular_file(entry_ec) || entry_ec) {
            continue;
        }
        const auto file_size = it->file_size(entry_ec);
        if (!entry_ec) {
            metrics.size += file_size;
        }
        const auto mod_time = it->last_write_time(entry_ec);
        if (!entry_ec && (!metrics.has_files || mod_time > metrics.modified)) {
            metrics.modified = mod_time;
        }
        metrics.has_files = true;
    }
    return metrics;
}

bool IsStrictlyInside(const fs::path& base, const fs::path& candidate) noexcept {
    if (base.empty() || candidate.empty()) {
        return false;
    }
    std::error_code ec;
    auto norm_base = fs::weakly_canonical(base, ec);
    if (ec) {
        norm_base = base.lexically_normal();
    }
    auto norm_cand = fs::weakly_canonical(candidate, ec);
    if (ec) {
        norm_cand = candidate.lexically_normal();
    }
    if (norm_base == norm_cand) {
        return false;
    }
    const auto rel = norm_cand.lexically_relative(norm_base);
    if (rel.empty() || rel.is_absolute()) {
        return false;
    }
    return std::ranges::none_of(rel, [](const fs::path& part) { return part == ".." || part == "."; });
}

void CollectSaveEntriesInUserDir(const fs::path& user_dir, std::string_view user_label,
                                 std::vector<DataEntry>& entries) {
    std::error_code ec;
    if (!fs::is_directory(user_dir, ec) || ec) {
        return;
    }
    for (const auto& entry : fs::directory_iterator{user_dir, ec}) {
        if (!entry.is_directory(ec)) {
            continue;
        }
        const auto filename = entry.path().filename().string();
        const auto metrics = MeasurePath(entry.path());
        if (!metrics.has_files && metrics.size == 0) {
            continue;
        }
        if (Common::FS::SaveImport::IsSaveBackupPath(entry.path())) {
            constexpr std::string_view marker = ".backup-";
            const auto title_id = ParseHexTitleId(std::string_view{filename}.substr(0, 16));
            const auto stamp = filename.substr(16 + marker.size());
            std::string detail = user_label.empty()
                                     ? fmt::format("Save Backup ({})", stamp)
                                     : fmt::format("Save Backup ({}, {})", user_label, stamp);
            entries.push_back(DataEntry{
                .name = filename.substr(0, 16),
                .detail = std::move(detail),
                .path = entry.path(),
                .title_id = title_id.value_or(0),
                .size = metrics.size,
                .modified = metrics.modified,
                .is_backup = true,
            });
            continue;
        }
        if (const auto title_id = ParseHexTitleId(filename)) {
            std::string detail = user_label.empty()
                                     ? std::string{"Save Data"}
                                     : fmt::format("Save Data ({})", user_label);
            entries.push_back(DataEntry{
                .name = filename,
                .detail = std::move(detail),
                .path = entry.path(),
                .title_id = *title_id,
                .size = metrics.size,
                .modified = metrics.modified,
                .is_backup = false,
            });
        }
    }
}

} // namespace

const fs::path GetDataDir(DataDir dir, const std::string& user_id) {
    const fs::path nand_dir = Common::FS::GetEdenPath(Common::FS::EdenPath::NANDDir);
    const fs::path save_dir = Common::FS::GetEdenPath(Common::FS::EdenPath::SaveDir);

    switch (dir) {
    case DataDir::Saves: {
        const fs::path base = save_dir / "user" / "save" / "0000000000000000";
        return user_id.empty() ? base : (base / user_id);
    }
    case DataDir::UserNand:
        return nand_dir / "user" / "Contents" / "registered";
    case DataDir::SysNand:
        // NB: do NOT delete save
        // that contains profile data and other stuff
        return nand_dir / "system" / "Contents" / "registered";
    case DataDir::Mods:
        return Common::FS::GetEdenPath(Common::FS::EdenPath::LoadDir);
    case DataDir::Shaders:
        return Common::FS::GetEdenPath(Common::FS::EdenPath::ShaderDir);
    case DataDir::Screenshots:
        return Common::FS::GetEdenPath(Common::FS::EdenPath::ScreenshotsDir);
    case DataDir::Dumps:
        return Common::FS::GetEdenPath(Common::FS::EdenPath::DumpDir);
    case DataDir::Sdmc:
        return Common::FS::GetEdenPath(Common::FS::EdenPath::SDMCDir);
    case DataDir::Logs:
        return Common::FS::GetEdenPath(Common::FS::EdenPath::LogDir);
    default:
        UNIMPLEMENTED();
    }

    return {};
}

const std::string GetDataDirString(DataDir dir, const std::string& user_id) {
    const auto dir_string = GetDataDir(dir, user_id).string();
    std::error_code ec;
    std::filesystem::create_directories(dir_string, ec);
    return dir_string;
}

u64 ClearDir(DataDir dir, const std::string& user_id) {
    const fs::path data_dir = GetDataDir(dir, user_id);
    std::error_code ec;
    const u64 result = fs::remove_all(data_dir, ec);
    // mkpath at the end just so it actually exists
    fs::create_directories(data_dir, ec);
    return result;
}

std::string ReadableBytesSize(u64 size) noexcept {
    constexpr std::array<std::string_view, 6> units{"B", "KB", "MB", "GB", "TB", "PB"};
    constexpr u64 base = 1000;
    if (size == 0) {
        return "0 B";
    }
    const auto digit_groups =
        std::min<u64>(static_cast<u64>(std::log10(size) / std::log10(base)), units.size() - 1);
    return fmt::format("{:.1f} {}", size / std::pow(base, digit_groups), units[digit_groups]);
}

u64 DirectorySize(const fs::path& dir) noexcept {
    return MeasurePath(dir).size;
}

DiskSpaceInfo GetDiskSpace(const fs::path& dir) noexcept {
    std::error_code ec;
    fs::path probe = dir;
    while (!probe.empty() && (!fs::exists(probe, ec) || ec)) {
        const auto parent = probe.parent_path();
        if (parent == probe) {
            break;
        }
        probe = parent;
    }
    if (probe.empty()) {
        return {};
    }
    const auto space = fs::space(probe, ec);
    if (ec) {
        return {};
    }
    return DiskSpaceInfo{
        .capacity = space.capacity == static_cast<std::uintmax_t>(-1) ? 0 : space.capacity,
        .free = space.free == static_cast<std::uintmax_t>(-1) ? 0 : space.free,
        .available = space.available == static_cast<std::uintmax_t>(-1) ? 0 : space.available,
    };
}

u64 DataDirSize(DataDir dir, const std::string& user_id) {
    return DirectorySize(GetDataDir(dir, user_id));
}

std::vector<DataEntry> ListDataDirEntries(DataDir dir, const std::string& user_id) {
    std::vector<DataEntry> entries;
    const fs::path root = GetDataDir(dir, user_id);
    std::error_code ec;
    if (!fs::is_directory(root, ec) || ec) {
        return entries;
    }

    if (dir == DataDir::Saves) {
        if (!user_id.empty()) {
            CollectSaveEntriesInUserDir(root, {}, entries);
        } else {
            for (const auto& user_entry : fs::directory_iterator{root, ec}) {
                if (!user_entry.is_directory(ec)) {
                    continue;
                }
                const auto folder = user_entry.path().filename().string();
                std::string label;
                if (folder == "0000000000000000") {
                    label = "Device";
                } else if (folder == "00000000000000000000000000000000") {
                    label = "No profile";
                } else if (folder.size() >= 8) {
                    label = folder.substr(0, 8);
                } else {
                    label = folder;
                }
                CollectSaveEntriesInUserDir(user_entry.path(), label, entries);
            }
        }
    } else if (dir == DataDir::Shaders) {
        for (const auto& entry : fs::directory_iterator{root, ec}) {
            const auto name = entry.path().filename().string();
            if (entry.is_directory(ec) && (name == "vulkan" || name == "opengl")) {
                const std::string detail =
                    name == "vulkan" ? "Vulkan Pipeline Cache" : "OpenGL Pipeline Cache";
                std::error_code sub_ec;
                for (const auto& sub : fs::directory_iterator{entry.path(), sub_ec}) {
                    const auto metrics = MeasurePath(sub.path());
                    if (metrics.size == 0 && !metrics.has_files) {
                        continue;
                    }
                    const auto stem = sub.path().stem().string();
                    const auto title_id = ParseHexTitleId(stem);
                    entries.push_back(DataEntry{
                        .name = sub.path().filename().string(),
                        .detail = detail,
                        .path = sub.path(),
                        .title_id = title_id.value_or(0),
                        .size = metrics.size,
                        .modified = metrics.modified,
                    });
                }
                continue;
            }
            const auto metrics = MeasurePath(entry.path());
            if (metrics.size == 0 && !metrics.has_files) {
                continue;
            }
            const auto stem = entry.is_directory(ec) ? name : entry.path().stem().string();
            const auto title_id = ParseHexTitleId(stem);
            entries.push_back(DataEntry{
                .name = name,
                .detail = "Shader Cache",
                .path = entry.path(),
                .title_id = title_id.value_or(0),
                .size = metrics.size,
                .modified = metrics.modified,
            });
        }
    } else {
        for (const auto& entry : fs::directory_iterator{root, ec}) {
            const auto metrics = MeasurePath(entry.path());
            if (metrics.size == 0 && !metrics.has_files) {
                continue;
            }
            const auto name = entry.path().filename().string();
            const auto title_id = ParseHexTitleId(name);
            std::string detail;
            switch (dir) {
            case DataDir::Mods: {
                std::size_t mod_count = 0;
                std::error_code mod_ec;
                if (entry.is_directory(mod_ec)) {
                    for (const auto& sub : fs::directory_iterator{entry.path(), mod_ec}) {
                        if (sub.is_directory(mod_ec)) {
                            ++mod_count;
                        }
                    }
                }
                detail = mod_count > 0 ? fmt::format("{} mod(s)", mod_count) : "Mod Data";
                break;
            }
            case DataDir::Dumps:
                detail = "Game Dump";
                break;
            case DataDir::UserNand:
                detail = "User NAND Content";
                break;
            case DataDir::SysNand:
                detail = "System NAND Content";
                break;
            case DataDir::Screenshots:
                detail = "Screenshot";
                break;
            case DataDir::Sdmc:
                detail = "SDMC Data";
                break;
            case DataDir::Logs:
                detail = "Log File";
                break;
            default:
                break;
            }
            entries.push_back(DataEntry{
                .name = name,
                .detail = std::move(detail),
                .path = entry.path(),
                .title_id = title_id.value_or(0),
                .size = metrics.size,
                .modified = metrics.modified,
            });
        }
    }

    std::ranges::sort(entries, [](const DataEntry& a, const DataEntry& b) {
        if (a.size != b.size) {
            return a.size > b.size;
        }
        return a.name < b.name;
    });
    return entries;
}

bool RemoveDataEntry(DataDir dir, const fs::path& entry_path, const std::string& user_id) {
    const fs::path base = GetDataDir(dir, user_id);
    if (!IsStrictlyInside(base, entry_path)) {
        return false;
    }
    std::error_code ec;
    if (!fs::exists(entry_path, ec) || ec) {
        return false;
    }
    fs::remove_all(entry_path, ec);
    if (ec) {
        return false;
    }
    std::error_code check_ec;
    return !fs::exists(entry_path, check_ec);
}

u64 ClearSaveBackups(const std::string& user_id) {
    const auto entries = ListDataDirEntries(DataDir::Saves, user_id);
    u64 freed = 0;
    for (const auto& entry : entries) {
        if (entry.is_backup && Common::FS::SaveImport::DeleteSaveBackup(entry.path)) {
            freed += entry.size;
        }
    }
    return freed;
}

} // namespace FrontendCommon::DataManager
