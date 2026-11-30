// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Lichii Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "common/fs/path_util.h"
#include "common/fs/save_import.h"
#include "frontend_common/data_manager.h"

namespace fs = std::filesystem;

namespace {

constexpr u64 TitleId = 0x0100000000010000ULL;

struct TempDir {
    TempDir() {
        std::random_device rd;
        path = fs::temp_directory_path() /
               ("veshiru-save-import-" + std::to_string(rd()) + "-" + std::to_string(counter++));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    fs::path path;
    static inline int counter = 0;
};

void WriteText(const fs::path& file, const std::string& content) {
    fs::create_directories(file.parent_path());
    std::ofstream{file, std::ios::binary} << content;
}

void WriteBytes(const fs::path& file, const std::vector<u8>& bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream stream{file, std::ios::binary};
    stream.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
}

std::string ReadText(const fs::path& file) {
    std::ifstream stream{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
}

void AppendLE32(std::vector<u8>& out, u32 value) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<u8>((value >> (i * 8)) & 0xFF));
    }
}

void WriteEdenProfileStore(const fs::path& nand_dir, const std::array<u8, 16>& uuid,
                           std::string_view name) {
    std::vector<u8> store(0x650, 0);
    u8* entry = store.data() + 0x10;
    std::memcpy(entry, uuid.data(), uuid.size());
    std::memcpy(entry + 0x28, name.data(), (std::min)(name.size(), std::size_t{0x1F}));
    WriteBytes(nand_dir / "system/save/8000000000000010/su/avators/profiles.dat", store);
}

} // namespace

TEST_CASE("UserFolderName matches SaveDataFactory's user folder layout", "[common][save_import]") {
    const std::array<u8, 16> uuid{
        0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01,
        0xF0, 0xDE, 0xBC, 0x9A, 0x78, 0x56, 0x34, 0x12,
    };
    CHECK(Common::FS::SaveImport::UserFolderName(uuid) == "123456789ABCDEF00102030405060708");
}

TEST_CASE("FindSaves reads Eden-family saves, profile names and the no-profile folder",
          "[common][save_import]") {
    TempDir dir;
    const auto nand = dir.path / "nand";
    const std::array<u8, 16> uuid{
        0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x00, 0x11,
        0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99,
    };
    const auto user_folder = Common::FS::SaveImport::UserFolderName(uuid);
    WriteEdenProfileStore(nand, uuid, "Link");

    const auto profile_save =
        nand / "user/save/0000000000000000" / user_folder / "0100000000010000/game.sav";
    const auto no_profile_save = nand /
                                 "user/save/0000000000000000/"
                                 "00000000000000000000000000000000/0100000000010000/loose.sav";
    const auto other_title_save =
        nand / "user/save/0000000000000000" / user_folder / "0100000000020000/other.sav";
    WriteText(profile_save, "profile save");
    WriteText(no_profile_save, "unpacked dump save");
    WriteText(other_title_save, "different game");

    const auto saves = Common::FS::SaveImport::FindSaves(dir.path, "Eden", TitleId);
    REQUIRE(saves.size() == 2);

    const auto profile_it = std::ranges::find_if(
        saves, [&](const auto& s) { return s.user_id == user_folder; });
    REQUIRE(profile_it != saves.end());
    CHECK(profile_it->emulator == "Eden");
    CHECK(profile_it->profile == "Link");
    CHECK_FALSE(profile_it->device);
    CHECK(profile_it->size == std::string{"profile save"}.size());

    const auto no_profile_it = std::ranges::find_if(saves, [](const auto& s) {
        return s.user_id == "00000000000000000000000000000000";
    });
    REQUIRE(no_profile_it != saves.end());
    CHECK(no_profile_it->profile == "No profile");
}

TEST_CASE("FindSaves accepts a nand directory, portable user/nand, or direct save folder",
          "[common][save_import]") {
    TempDir dir;
    const auto user = "11111111222222223333333344444444";
    WriteText(dir.path / "nand/user/save/0000000000000000" / user / "0100000000010000/a.bin",
              "from nand");
    WriteText(dir.path / "portable/user/nand/user/save/0000000000000000" / user /
                  "0100000000010000/b.bin",
              "from portable");

    CHECK(Common::FS::SaveImport::FindSaves(dir.path / "nand", "Folder", TitleId).size() == 1);
    CHECK(Common::FS::SaveImport::FindSaves(dir.path / "portable", "Folder", TitleId).size() == 1);
    CHECK(Common::FS::SaveImport::FindSaves(
              dir.path / "nand/user/save/0000000000000000" / user / "0100000000010000", "Folder",
              TitleId)
              .size() == 1);
}

TEST_CASE("FindSaves reads Ryujinx imkvdb.arc and Profiles.json", "[common][save_import]") {
    TempDir dir;
    const std::array<u8, 16> raw_user{
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE,
    };

    std::vector<u8> imkv;
    imkv.insert(imkv.end(), {'I', 'M', 'K', 'V'});
    AppendLE32(imkv, 0);
    AppendLE32(imkv, 2);

    const auto append_entry = [&](u64 entry_title, u64 save_id) {
        imkv.insert(imkv.end(), {'I', 'M', 'E', 'N'});
        AppendLE32(imkv, 0x40);
        AppendLE32(imkv, 0x40);
        std::vector<u8> key(0x40, 0);
        for (int i = 0; i < 8; ++i) {
            key[i] = static_cast<u8>((entry_title >> (i * 8)) & 0xFF);
        }
        std::memcpy(key.data() + 0x08, raw_user.data(), raw_user.size());
        key[0x20] = 1; // Account save
        key[0x24] = 1; // User save space
        imkv.insert(imkv.end(), key.begin(), key.end());

        std::vector<u8> value(0x40, 0);
        for (int i = 0; i < 8; ++i) {
            value[i] = static_cast<u8>((save_id >> (i * 8)) & 0xFF);
        }
        imkv.insert(imkv.end(), value.begin(), value.end());
    };
    append_entry(TitleId, 7);
    append_entry(0x0100000000020000ULL, 8);

    WriteBytes(dir.path / "bis/system/save/8000000000000000/0/imkvdb.arc", imkv);
    WriteText(dir.path / "system/Profiles.json",
              R"({"profiles":[{"user_id":"fedcba98-7654-3210-0000-000000000001","name":"Zelda"}]})");
    WriteText(dir.path / "bis/user/save/0000000000000007/0/main", "ryujinx save");
    WriteText(dir.path / "bis/user/save/0000000000000008/0/main", "other ryujinx save");

    const auto saves = Common::FS::SaveImport::FindSaves(dir.path, "Ryujinx", TitleId);
    REQUIRE(saves.size() == 1);
    CHECK(saves[0].emulator == "Ryujinx");
    CHECK(saves[0].profile == "Zelda");
    CHECK(saves[0].user_id == "0000000000000007");
    CHECK_FALSE(saves[0].device);
    CHECK(saves[0].size == std::string{"ryujinx save"}.size());
}

TEST_CASE("ImportSave backs up existing save data, copies source, and manages save backups",
          "[common][save_import]") {
    TempDir dir;
    const auto user_dir =
        dir.path / "nand/user/save/0000000000000000/11111111222222223333333344444444";
    const auto source = dir.path / "source/0100000000010000";
    const auto destination = user_dir / "0100000000010000";
    WriteText(source / "slot1/progress.dat", "imported progress");
    WriteText(destination / "old.dat", "previous progress");

    REQUIRE(Common::FS::SaveImport::ImportSave(source, destination));
    CHECK(ReadText(destination / "slot1/progress.dat") == "imported progress");
    CHECK_FALSE(fs::exists(destination / "old.dat"));

    fs::path backup_dir;
    for (const auto& entry : fs::directory_iterator{user_dir}) {
        if (entry.path().filename().string().starts_with("0100000000010000.backup-")) {
            backup_dir = entry.path();
            CHECK(ReadText(entry.path() / "old.dat") == "previous progress");
        }
    }
    REQUIRE_FALSE(backup_dir.empty());
    CHECK(Common::FS::SaveImport::IsSaveBackupPath(backup_dir));
    CHECK_FALSE(Common::FS::SaveImport::IsSaveBackupPath(destination));

    // FindSaves discovers both the active save and the backup created by ImportSave.
    const auto discovered = Common::FS::SaveImport::FindSaves(dir.path, "Veshiru", TitleId);
    CHECK(discovered.size() == 2);

    // DeleteSaveBackup removes only `.backup-*` directories and refuses active saves.
    CHECK_FALSE(Common::FS::SaveImport::DeleteSaveBackup(destination));
    CHECK(Common::FS::SaveImport::DeleteSaveBackup(backup_dir));
    CHECK_FALSE(fs::exists(backup_dir));
    CHECK(fs::exists(destination));

    SECTION("Importing a folder onto itself is rejected") {
        CHECK_FALSE(Common::FS::SaveImport::ImportSave(destination, destination));
        CHECK(ReadText(destination / "slot1/progress.dat") == "imported progress");
    }

    SECTION("Missing source fails without touching destination") {
        CHECK_FALSE(Common::FS::SaveImport::ImportSave(dir.path / "missing", destination));
        CHECK(ReadText(destination / "slot1/progress.dat") == "imported progress");
    }

    SECTION("Fresh destination imports without creating a backup") {
        const auto fresh = dir.path / "fresh/0100000000010000";
        REQUIRE(Common::FS::SaveImport::ImportSave(source, fresh));
        CHECK(ReadText(fresh / "slot1/progress.dat") == "imported progress");
    }
}

TEST_CASE("DataManager lists per-item storage entries, deletes individual items, and clears save backups",
          "[frontend_common][data_manager]") {
    using namespace FrontendCommon::DataManager;
    TempDir dir;
    const auto old_save = Common::FS::GetEdenPath(Common::FS::EdenPath::SaveDir);
    const auto old_shader = Common::FS::GetEdenPath(Common::FS::EdenPath::ShaderDir);
    const auto old_dump = Common::FS::GetEdenPath(Common::FS::EdenPath::DumpDir);
    struct RestorePaths {
        fs::path save;
        fs::path shader;
        fs::path dump;
        ~RestorePaths() {
            Common::FS::SetEdenPath(Common::FS::EdenPath::SaveDir, save);
            Common::FS::SetEdenPath(Common::FS::EdenPath::ShaderDir, shader);
            Common::FS::SetEdenPath(Common::FS::EdenPath::DumpDir, dump);
        }
    } restore{old_save, old_shader, old_dump};

    fs::create_directories(dir.path / "nand");
    fs::create_directories(dir.path / "shader");
    fs::create_directories(dir.path / "dump");
    Common::FS::SetEdenPath(Common::FS::EdenPath::SaveDir, dir.path / "nand");
    Common::FS::SetEdenPath(Common::FS::EdenPath::ShaderDir, dir.path / "shader");
    Common::FS::SetEdenPath(Common::FS::EdenPath::DumpDir, dir.path / "dump");

    const std::string user_id = "11111111222222223333333344444444";
    const auto active_save =
        dir.path / "nand/user/save/0000000000000000" / user_id / "0100000000010000";
    const auto backup_save =
        dir.path / "nand/user/save/0000000000000000" / user_id / "0100000000010000.backup-20261130-120000";
    WriteText(active_save / "save.bin", "active-save-data");
    WriteText(backup_save / "save.bin", "backup-save-data-longer");
    WriteText(dir.path / "shader/vulkan/0100000000010000.bin", "vulkan-cache");
    WriteText(dir.path / "dump/0100000000010000/romfs/data.bin", "dumped-romfs");

    const auto save_entries = ListDataDirEntries(DataDir::Saves);
    REQUIRE(save_entries.size() == 2);
    CHECK(save_entries[0].is_backup);
    CHECK(save_entries[0].title_id == TitleId);
    CHECK_FALSE(save_entries[1].is_backup);
    CHECK(save_entries[1].title_id == TitleId);

    // ClearSaveBackups deletes only `.backup-*` directories and preserves active saves.
    const u64 freed = ClearSaveBackups();
    CHECK(freed == std::string{"backup-save-data-longer"}.size());
    CHECK_FALSE(fs::exists(backup_save));
    CHECK(fs::exists(active_save));

    // RemoveDataEntry refuses paths outside the target DataDir and removes valid entries inside it.
    CHECK_FALSE(RemoveDataEntry(DataDir::Dumps, active_save));
    CHECK_FALSE(RemoveDataEntry(DataDir::Dumps, GetDataDir(DataDir::Dumps)));
    const auto dump_entries = ListDataDirEntries(DataDir::Dumps);
    REQUIRE(dump_entries.size() == 1);
    CHECK(RemoveDataEntry(DataDir::Dumps, dump_entries[0].path));
    CHECK(DataDirSize(DataDir::Dumps) == 0);
}
