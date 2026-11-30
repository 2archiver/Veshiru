// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Lichii Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "common/fs/save_import.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <system_error>

#include <fmt/format.h>

#include "common/fs/path_util.h"

namespace fs = std::filesystem;

namespace Common::FS::SaveImport {

namespace {

constexpr std::string_view ZeroSpace = "0000000000000000";
constexpr std::string_view NoProfileFolder = "00000000000000000000000000000000";
constexpr std::size_t ProfileStoreSize = 0x650;
constexpr std::size_t ProfileStoreHeaderSize = 0x10;
constexpr std::size_t ProfileEntrySize = 0xC8;
constexpr std::size_t ProfileCount = 8;
constexpr std::size_t ProfileNameOffset = 0x28;
constexpr std::size_t ProfileNameSize = 0x20;

u64 ReadLE64(const u8* data) {
    u64 value = 0;
    for (int i = 7; i >= 0; --i) {
        value = (value << 8) | data[i];
    }
    return value;
}

u32 ReadLE32(const u8* data) {
    return static_cast<u32>(data[0]) | (static_cast<u32>(data[1]) << 8) |
           (static_cast<u32>(data[2]) << 16) | (static_cast<u32>(data[3]) << 24);
}

bool IsHex(std::string_view text, std::size_t length) {
    return text.size() == length && std::ranges::all_of(text, [](unsigned char c) {
               return std::isxdigit(c) != 0;
           });
}

std::string Upper(std::string_view text) {
    std::string out{text};
    for (char& c : out) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string TitleFolderName(u64 title_id) {
    return fmt::format("{:016X}", title_id);
}

bool Exists(const fs::path& path) {
    std::error_code ec;
    return fs::exists(path, ec) && !ec;
}

bool IsDirectory(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(path, ec) && !ec;
}

bool IsFile(const fs::path& path) {
    std::error_code ec;
    return fs::is_regular_file(path, ec) && !ec;
}

struct DirStats {
    u64 size = 0;
    fs::file_time_type modified{};
    bool has_files = false;
};

std::optional<DirStats> InspectDirectory(const fs::path& dir) {
    if (!IsDirectory(dir)) {
        return std::nullopt;
    }
    DirStats stats;
    std::error_code ec;
    for (fs::recursive_directory_iterator it{dir, fs::directory_options::skip_permission_denied,
                                             ec},
         end;
         !ec && it != end; it.increment(ec)) {
        std::error_code entry_ec;
        if (!it->is_regular_file(entry_ec) || entry_ec) {
            continue;
        }
        const auto file_size = it->file_size(entry_ec);
        if (!entry_ec) {
            stats.size += file_size;
        }
        const auto write_time = it->last_write_time(entry_ec);
        if (!entry_ec && (!stats.has_files || write_time > stats.modified)) {
            stats.modified = write_time;
        }
        stats.has_files = true;
    }
    if (!stats.has_files) {
        return std::nullopt;
    }
    return stats;
}

std::map<std::string, std::string> ReadEdenProfiles(const fs::path& nand_dir) {
    std::map<std::string, std::string> profiles;
    const auto path =
        nand_dir / "system" / "save" / "8000000000000010" / "su" / "avators" / "profiles.dat";
    std::ifstream stream{path, std::ios::binary};
    std::array<u8, ProfileStoreSize> data{};
    if (!stream.read(reinterpret_cast<char*>(data.data()), data.size())) {
        return profiles;
    }
    for (std::size_t i = 0; i < ProfileCount; ++i) {
        const u8* entry = data.data() + ProfileStoreHeaderSize + i * ProfileEntrySize;
        std::array<u8, 16> uuid{};
        std::memcpy(uuid.data(), entry, uuid.size());
        if (std::ranges::all_of(uuid, [](u8 b) { return b == 0; })) {
            continue;
        }
        const char* raw_name = reinterpret_cast<const char*>(entry + ProfileNameOffset);
        const auto end = std::find(raw_name, raw_name + ProfileNameSize, '\0');
        std::string name{raw_name, end};
        if (!name.empty()) {
            profiles.emplace(UserFolderName(uuid), std::move(name));
        }
    }
    return profiles;
}

fs::path CanonicalOrSelf(const fs::path& path) {
    std::error_code ec;
    const auto canonical = fs::weakly_canonical(path, ec);
    return ec ? path.lexically_normal() : canonical;
}

std::string MakeProfileLabel(bool device, const std::string& user_id,
                             const std::map<std::string, std::string>& profiles) {
    if (device) {
        return "Device";
    }
    if (const auto it = profiles.find(user_id); it != profiles.end()) {
        return it->second;
    }
    if (user_id == NoProfileFolder) {
        return "No profile";
    }
    return {};
}

void FindEdenSavesInUserDir(const fs::path& user_dir, std::string_view emulator,
                            const std::string& user_id, bool device,
                            const std::string& title_folder,
                            const std::map<std::string, std::string>& profiles,
                            std::set<fs::path>& seen, std::vector<FoundSave>& found) {
    const auto title_path = user_dir / title_folder;
    if (const auto info = InspectDirectory(title_path);
        info && seen.insert(CanonicalOrSelf(title_path)).second) {
        found.push_back(FoundSave{
            .emulator = std::string{emulator},
            .profile = MakeProfileLabel(device, user_id, profiles),
            .user_id = user_id,
            .device = device,
            .path = title_path,
            .modified = info->modified,
            .size = info->size,
        });
    }

    const std::string backup_prefix = fmt::format("{}.backup-", title_folder);
    std::error_code ec;
    for (const auto& sub : fs::directory_iterator{user_dir, ec}) {
        if (!sub.is_directory(ec)) {
            continue;
        }
        const auto sub_name = sub.path().filename().string();
        if (!sub_name.starts_with(backup_prefix)) {
            continue;
        }
        const auto info = InspectDirectory(sub.path());
        if (!info || !seen.insert(CanonicalOrSelf(sub.path())).second) {
            continue;
        }
        const auto stamp = sub_name.substr(backup_prefix.size());
        const auto base_profile = MakeProfileLabel(device, user_id, profiles);
        std::string backup_profile = base_profile.empty()
                                         ? fmt::format("Backup ({})", stamp)
                                         : fmt::format("{} (Backup {})", base_profile, stamp);
        found.push_back(FoundSave{
            .emulator = std::string{emulator},
            .profile = std::move(backup_profile),
            .user_id = user_id,
            .device = device,
            .path = sub.path(),
            .modified = info->modified,
            .size = info->size,
        });
    }
}

void FindEdenSaves(const fs::path& nand_dir, std::string_view emulator,
                   const std::string& title_folder, std::set<fs::path>& seen,
                   std::vector<FoundSave>& found) {
    const auto save_root = nand_dir / "user" / "save" / ZeroSpace;
    if (!IsDirectory(save_root)) {
        return;
    }
    const auto profiles = ReadEdenProfiles(nand_dir);
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator{save_root, ec}) {
        if (!entry.is_directory(ec)) {
            continue;
        }
        const auto folder = entry.path().filename().string();
        const bool device = folder == ZeroSpace;
        if (!device && !IsHex(folder, 32)) {
            continue;
        }
        const auto user_id = Upper(folder);
        FindEdenSavesInUserDir(entry.path(), emulator, user_id, device, title_folder, profiles,
                               seen, found);
    }
}

std::map<std::string, std::string> ReadRyujinxProfiles(const fs::path& root) {
    std::map<std::string, std::string> profiles;
    std::ifstream stream{root / "system" / "Profiles.json", std::ios::binary};
    if (!stream) {
        return profiles;
    }
    const std::string text{std::istreambuf_iterator<char>{stream},
                           std::istreambuf_iterator<char>{}};
    const auto find_string = [&](std::string_view key, std::size_t from,
                                 std::size_t limit) -> std::string {
        const auto key_pos = text.find(key, from);
        if (key_pos == std::string::npos || key_pos >= limit) {
            return {};
        }
        const auto colon = text.find(':', key_pos + key.size());
        const auto open = colon == std::string::npos ? std::string::npos : text.find('"', colon);
        const auto close = open == std::string::npos ? std::string::npos : text.find('"', open + 1);
        if (close == std::string::npos || close >= limit) {
            return {};
        }
        return text.substr(open + 1, close - open - 1);
    };
    std::size_t pos = 0;
    while ((pos = text.find("\"user_id\"", pos)) != std::string::npos) {
        const auto block_end = text.find('}', pos);
        if (block_end == std::string::npos) {
            break;
        }
        auto id = find_string("\"user_id\"", pos, block_end);
        auto name = find_string("\"name\"", pos, block_end);
        std::erase(id, '-');
        if (IsHex(id, 32) && !name.empty()) {
            profiles.emplace(Upper(id), std::move(name));
        }
        pos = block_end + 1;
    }
    return profiles;
}

void FindRyujinxSaves(const fs::path& root, std::string_view emulator, u64 title_id,
                      std::set<fs::path>& seen, std::vector<FoundSave>& found) {
    const auto imkvdb =
        root / "bis" / "system" / "save" / "8000000000000000" / "0" / "imkvdb.arc";
    std::ifstream stream{imkvdb, std::ios::binary};
    if (!stream) {
        return;
    }
    const std::vector<u8> data{std::istreambuf_iterator<char>{stream},
                               std::istreambuf_iterator<char>{}};
    if (data.size() < 12 || std::memcmp(data.data(), "IMKV", 4) != 0) {
        return;
    }
    const auto profiles = ReadRyujinxProfiles(root);
    const u32 count = ReadLE32(data.data() + 8);
    std::size_t offset = 12;
    for (u32 i = 0; i < count && offset + 12 <= data.size(); ++i) {
        if (std::memcmp(data.data() + offset, "IMEN", 4) != 0) {
            break;
        }
        const u32 key_size = ReadLE32(data.data() + offset + 4);
        const u32 value_size = ReadLE32(data.data() + offset + 8);
        offset += 12;
        if (offset + key_size + value_size > data.size()) {
            break;
        }
        const u8* key = data.data() + offset;
        const u8* value = key + key_size;
        offset += key_size + value_size;
        if (key_size < 0x28 || value_size < 8) {
            continue;
        }
        const u64 entry_title_id = ReadLE64(key);
        const u8 save_type = key[0x20];
        const u8 save_space = key[0x24];
        if (entry_title_id != title_id || (save_space != 1 && save_space != 2)) {
            continue;
        }
        const u64 save_id = ReadLE64(value);
        const auto save_folder = fmt::format("{:016x}", save_id);
        for (const char* sub : {"0", "1"}) {
            const auto path = root / "bis" / "user" / "save" / save_folder / sub;
            const auto info = InspectDirectory(path);
            if (!info || !seen.insert(CanonicalOrSelf(path)).second) {
                continue;
            }
            // Account save keys store the 128-bit UserId as two little-endian u64s at +0x08;
            // Profiles.json writes that UInt128 in standard high-then-low hex.
            std::array<u8, 16> raw_user{};
            std::memcpy(raw_user.data(), key + 0x08, raw_user.size());
            const auto user_hex = UserFolderName(raw_user);
            std::string profile;
            if (save_type == 3) {
                profile = "Device";
            } else if (const auto it = profiles.find(user_hex); it != profiles.end()) {
                profile = it->second;
            }
            found.push_back(FoundSave{
                .emulator = std::string{emulator},
                .profile = std::move(profile),
                .user_id = Upper(save_folder),
                .device = save_type == 3,
                .path = path,
                .modified = info->modified,
                .size = info->size,
            });
        }
    }
}

std::vector<fs::path> DataRoots() {
    std::vector<fs::path> roots;
#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA"); appdata && *appdata) {
        roots.emplace_back(appdata);
    }
#else
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg) {
        roots.emplace_back(xdg);
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        roots.push_back(fs::path{home} / ".local" / "share");
#ifdef __APPLE__
        roots.push_back(fs::path{home} / "Library" / "Application Support");
#endif
    }
#endif
    return roots;
}

std::vector<fs::path> ConfigRoots() {
    std::vector<fs::path> roots;
#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA"); appdata && *appdata) {
        roots.emplace_back(appdata);
    }
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        roots.emplace_back(xdg);
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        roots.push_back(fs::path{home} / ".config");
#ifdef __APPLE__
        roots.push_back(fs::path{home} / "Library" / "Application Support");
#endif
    }
#endif
    return roots;
}

fs::path BackupPath(const fs::path& destination) {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    const auto stamp = fmt::format("{:04d}{:02d}{:02d}-{:02d}{:02d}{:02d}", tm.tm_year + 1900,
                                   tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    auto base = destination;
    base += fmt::format(".backup-{}", stamp);
    auto candidate = base;
    for (int suffix = 2; Exists(candidate); ++suffix) {
        candidate = base;
        candidate += fmt::format("-{}", suffix);
    }
    return candidate;
}

} // namespace

std::string UserFolderName(const std::array<u8, 16>& user_id) {
    const u64 low = ReadLE64(user_id.data());
    const u64 high = ReadLE64(user_id.data() + 8);
    return fmt::format("{:016X}{:016X}", high, low);
}

std::vector<FoundSave> FindSaves(const fs::path& root, std::string_view emulator, u64 title_id) {
    std::vector<FoundSave> found;
    std::set<fs::path> seen;
    const auto title_folder = TitleFolderName(title_id);
    for (const auto& candidate : {root / "nand", root / "user" / "nand", root}) {
        if (IsDirectory(candidate / "user" / "save")) {
            FindEdenSaves(candidate, emulator, title_folder, seen, found);
        }
    }
    for (const auto& candidate : {root, root / "portable"}) {
        if (IsFile(candidate / "bis" / "system" / "save" / "8000000000000000" / "0" /
                   "imkvdb.arc")) {
            FindRyujinxSaves(candidate, emulator, title_id, seen, found);
        }
    }
    if (found.empty()) {
        // Also support browsing directly to `.../user/save`, a `<32-hex>` profile folder, or the
        // `<16-hex>` title save/backup folder itself.
        if (IsDirectory(root / ZeroSpace)) {
            FindEdenSaves(root.parent_path().parent_path(), emulator, title_folder, seen, found);
        } else {
            const auto folder_name = root.filename().string();
            const bool is_user_dir = folder_name == ZeroSpace || IsHex(folder_name, 32);
            if (is_user_dir) {
                const auto nand_dir = root.parent_path().parent_path().parent_path();
                const auto profiles = ReadEdenProfiles(nand_dir);
                FindEdenSavesInUserDir(root, emulator, Upper(folder_name),
                                       folder_name == ZeroSpace, title_folder, profiles, seen,
                                       found);
            } else if (Upper(folder_name) == title_folder ||
                       Upper(folder_name).starts_with(title_folder + ".BACKUP-")) {
                if (const auto info = InspectDirectory(root);
                    info && seen.insert(CanonicalOrSelf(root)).second) {
                    const auto parent_name = root.parent_path().filename().string();
                    const bool device = parent_name == ZeroSpace;
                    const std::string user_id =
                        (device || IsHex(parent_name, 32)) ? Upper(parent_name) : std::string{};
                    found.push_back(FoundSave{
                        .emulator = std::string{emulator},
                        .profile = device ? "Device" : std::string{},
                        .user_id = user_id,
                        .device = device,
                        .path = root,
                        .modified = info->modified,
                        .size = info->size,
                    });
                }
            }
        }
    }
    return found;
}

std::vector<FoundSave> FindKnownSaves(u64 title_id) {
    std::vector<FoundSave> all;
    std::set<fs::path> seen;
    const auto append = [&](std::vector<FoundSave> saves) {
        for (auto& save : saves) {
            if (seen.insert(CanonicalOrSelf(save.path)).second) {
                all.push_back(std::move(save));
            }
        }
    };
    // Veshiru's own save folder is included so saves in another profile folder — such as the all-zero
    // no-profile folder used by unpacked dumps before `.nup`/`.nx` conversion — or local `.backup-*`
    // save backups can be imported into the active profile.
    append(FindSaves(GetEdenPath(EdenPath::SaveDir), "Veshiru", title_id));
    constexpr std::pair<std::string_view, std::string_view> emulators[] = {
        {"Veshiru", "veshiru"},   {"Eglantine", "eglantine"}, {"Satsuma", "satsuma"},
        {"Eden", "eden"},         {"Lichii", "lichii"},       {"Nemyu", "nemyu"},
        {"yuzu", "yuzu"},         {"suyu", "suyu"},           {"sudachi", "sudachi"},
        {"citron", "citron"},     {"torzu", "torzu"},
    };
    for (const auto& base : DataRoots()) {
        for (const auto& [label, folder] : emulators) {
            append(FindSaves(base / folder, label, title_id));
        }
    }
    for (const auto& base : ConfigRoots()) {
        append(FindSaves(base / "Ryujinx", "Ryujinx", title_id));
    }
    std::ranges::sort(all, [](const FoundSave& a, const FoundSave& b) {
        return a.modified > b.modified;
    });
    return all;
}

bool ImportSave(const fs::path& source, const fs::path& destination) {
    if (!InspectDirectory(source)) {
        return false;
    }
    std::error_code ec;
    if (Exists(destination) && fs::equivalent(source, destination, ec) && !ec) {
        return false;
    }
    fs::create_directories(destination.parent_path(), ec);
    if (ec) {
        return false;
    }
    fs::path backup;
    if (InspectDirectory(destination)) {
        backup = BackupPath(destination);
        fs::rename(destination, backup, ec);
        if (ec) {
            return false;
        }
    } else if (Exists(destination)) {
        fs::remove_all(destination, ec);
        if (ec) {
            return false;
        }
    }
    fs::copy(source, destination,
             fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) {
        std::error_code cleanup_ec;
        fs::remove_all(destination, cleanup_ec);
        if (!backup.empty()) {
            fs::rename(backup, destination, cleanup_ec);
        }
        return false;
    }
    return true;
}

bool IsSaveBackupPath(const fs::path& path) {
    if (!IsDirectory(path)) {
        return false;
    }
    const auto filename = path.filename().string();
    constexpr std::string_view marker = ".backup-";
    if (filename.size() <= 16 + marker.size()) {
        return false;
    }
    return IsHex(std::string_view{filename}.substr(0, 16), 16) &&
           std::string_view{filename}.substr(16, marker.size()) == marker;
}

bool DeleteSaveBackup(const fs::path& backup_path) {
    if (!IsSaveBackupPath(backup_path)) {
        return false;
    }
    std::error_code ec;
    fs::remove_all(backup_path, ec);
    return !ec && !Exists(backup_path);
}

} // namespace Common::FS::SaveImport
