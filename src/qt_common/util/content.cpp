// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/file_sys/card_image.h"
#include "qt_common/util/content.h"
#include "qt_common/util/game.h"

#include "common/artwork_cache.h"
#include "common/fs/fs.h"
#include "common/fs/path_util.h"
#include "common/hex_util.h"
#include "common/logging.h"
#include "core/crypto/key_manager.h"
#include "core/file_sys/content_archive.h"
#include "core/file_sys/control_metadata.h"
#include "core/file_sys/nca_metadata.h"
#include "core/file_sys/registered_cache.h"
#include "core/hle/service/acc/profile_manager.h"
#include "core/loader/nx.h"
#include "core/hle/service/am/am_types.h"
#include "frontend_common/content_manager.h"
#include "frontend_common/data_manager.h"
#include "frontend_common/firmware_manager.h"

#include <openssl/evp.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <string_view>
#include <vector>

#include "compress.h"
#include "qt_common/abstract/frontend.h"
#include "qt_common/abstract/progress.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/qt_common.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

#include <JlCompress.h>
#include <QFuture>
#include <QFutureWatcher>
#include <QtConcurrentRun>

namespace QtCommon::Content {

namespace {

// Computes the SHA-256 of a virtual file in a streaming fashion.
bool HashVirtualFile(const FileSys::VirtualFile& file, std::array<u8, 0x20>& out) {
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (ctx == nullptr) {
        return false;
    }

    std::vector<u8> buffer(4 * 1024 * 1024);
    bool ok = EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) == 1;
    const size_t size = file->GetSize();
    size_t offset = 0;
    while (ok && offset < size) {
        const size_t read_size = file->Read(buffer.data(), std::min(buffer.size(), size - offset),
                                            offset);
        if (read_size == 0) {
            break;
        }
        ok = EVP_DigestUpdate(ctx, buffer.data(), read_size) == 1;
        offset += read_size;
    }

    unsigned int digest_size = 0;
    if (ok && offset == size) {
        ok = EVP_DigestFinal_ex(ctx, out.data(), &digest_size) == 1 && digest_size == out.size();
    } else {
        ok = false;
    }

    EVP_MD_CTX_free(ctx);
    return ok;
}

// Four bytes as hex and, when printable, text: tells a plaintext NCA header (4e 43 41 33, NCA3)
// from an encrypted one or from something that is not an NCA at all.
std::string DescribeBytes(const u8* bytes) {
    const std::string hex = fmt::format("{:02x} {:02x} {:02x} {:02x}", bytes[0], bytes[1],
                                        bytes[2], bytes[3]);
    const bool printable =
        std::all_of(bytes, bytes + 4, [](u8 c) { return c >= 0x20 && c < 0x7f; });
    return printable ? fmt::format("{} ({})", hex, std::string(bytes, bytes + 4)) : hex;
}

std::string DescribeLeadingBytes(const FileSys::VirtualFile& file) {
    std::array<u8, 4> lead{};
    if (file->Read(lead.data(), lead.size(), 0) != lead.size()) {
        return "too short for an NCA header";
    }
    return DescribeBytes(lead.data());
}

std::string DescribeMagic(u32 magic) {
    u8 bytes[4];
    std::memcpy(bytes, &magic, sizeof(bytes));
    return DescribeBytes(bytes);
}

// What an install that could read nothing can still say about the package, from the platform byte
// of the title ids in its plaintext meta (.cnmt) files.
QString DescribePackagePlatform(FirmwareManager::FirmwarePlatform platform) {
    using FirmwareManager::FirmwarePlatform;
    switch (platform) {
    case FirmwarePlatform::Switch2:
        return tr("This is Switch 2 firmware: its official NCAs are encrypted with Switch 2 "
                  "console keys that a Switch 1 prod.keys does not contain, so it needs keys "
                  "dumped from your own Switch 2.");
    case FirmwarePlatform::Switch1:
        return tr("Its meta files identify it as Switch 1 firmware, which keys dumped from a "
                  "console running this firmware or newer can read.");
    case FirmwarePlatform::Both:
        return tr("Its meta files list both Switch 1 and Switch 2 system titles, so it needs keys "
                  "for both consoles.");
    case FirmwarePlatform::None:
        return tr("If this is Switch 2 firmware: its official NCAs are encrypted with Switch 2 "
                  "console keys that a Switch 1 prod.keys does not contain, so it needs keys "
                  "dumped from your own Switch 2.");
    }
    return {};
}

// Serializes a synthetic CNMT per title into `registered_dir`/yuzu_meta from the loose,
// hash-named NCAs that were just copied for a firmware install. A firmware dump without usable
// meta (.cnmt) NCAs — or whose meta NCAs cannot be opened, e.g. keys older than the firmware —
// is otherwise catalogued as nothing, and the install would look healthy while staying invisible
// to the emulator. Only called when a freshly created catalogue listed zero entries; the real
// meta NCAs always win when they exist. Returns the number of titles registered, 0 on failure.
size_t RegisterFirmwareMetaFromLooseNcas(const FileSys::VirtualDir& registered_dir,
                                         const std::vector<std::filesystem::path>& ncas) {
    if (registered_dir == nullptr) {
        return 0;
    }

    std::map<u64, std::vector<FileSys::ContentRecord>> records_by_title;
    // Status -> count, split by whether the header itself decrypted: a bad header points at the
    // keys or the dump, a good one that still fails points at the emulator.
    std::map<Loader::ResultStatus, size_t> unreadable;
    size_t header_ok_unreadable = 0;
    size_t seen = 0;
    // Rejected headers the installed key decrypted, and how many of them still hold a system
    // title id or the NCA magic somewhere: the difference between a new layout and another key.
    size_t probed = 0;
    size_t probed_title_ids = 0;
    size_t probed_nca_magic = 0;
    const bool header_key_present =
        Core::Crypto::KeyManager::Instance().HasKey(Core::Crypto::S256KeyType::Header);
    for (const auto& nca_path : ncas) {
        const std::string name = nca_path.filename().string();
        if (name.size() != 36 || !name.ends_with(".nca")) {
            // Hash-named content NCAs only; .cnmt.nca and otherwise named files carry no
            // records we can trust.
            continue;
        }
        ++seen;

        const auto nca_id = Common::HexStringToArray<0x10>(name.substr(0, 0x20));
        auto file = vfs->OpenFile(nca_path.generic_string(), FileSys::OpenMode::Read);
        if (file == nullptr) {
            LOG_WARNING(Frontend, "Skipping firmware NCA {}: could not be reopened", name);
            continue;
        }

        FileSys::NCA nca(file);
        if (nca.GetStatus() != Loader::ResultStatus::Success) {
            if (nca.HasValidHeader()) {
                ++header_ok_unreadable;
            } else if (header_key_present) {
                std::vector<u8> header;
                if (nca.GetDecryptedHeader(header)) {
                    ++probed;
                    const auto title_id =
                        FirmwareManager::FindSystemTitleIdInHeader(header.data(), header.size());
                    if (title_id) {
                        if (++probed_title_ids == 1) {
                            LOG_WARNING(Frontend,
                                        "Firmware NCA {}: the header the installed key decrypts "
                                        "holds system title id {:#018x} at offset {:#x}",
                                        name, title_id->second, title_id->first);
                        }
                    }
                    const std::string_view bytes(reinterpret_cast<const char*>(header.data()),
                                                 header.size());
                    if (bytes.find("NCA") != std::string_view::npos) {
                        ++probed_nca_magic;
                    }
                }
            }
            if (++unreadable[nca.GetStatus()] <= 8) {
                // What the installed header key makes of the first bytes: NCA3 when the key is
                // right, garbage when the dump is encrypted with another console's keys.
                const std::string decrypted =
                    header_key_present
                        ? fmt::format(", decrypts with the installed header key to {}",
                                      DescribeMagic(nca.GetDecryptedHeaderMagic()))
                        : std::string{};
                LOG_WARNING(Frontend,
                            "Skipping firmware NCA {}: could not be read ({}{}); {} bytes, "
                            "starts with {}{}",
                            name, static_cast<u16>(nca.GetStatus()),
                            nca.HasValidHeader() ? ", header decrypted" : "", file->GetSize(),
                            DescribeLeadingBytes(file), decrypted);
            }
            continue;
        }

        FileSys::ContentRecord record{};
        if (!HashVirtualFile(file, record.hash)) {
            LOG_WARNING(Frontend, "Skipping firmware NCA {}: could not be hashed", name);
            continue;
        }

        record.nca_id = nca_id;
        const u64 file_size = file->GetSize();
        for (size_t i = 0; i < record.size.size(); ++i) {
            record.size[i] = static_cast<u8>((file_size >> (8 * i)) & 0xFF);
        }
        record.type = FileSys::GetCRTypeFromNCAType(nca.GetType());
        record.id_offset = 0;

        records_by_title[nca.GetTitleId()].push_back(record);
    }

    if (!unreadable.empty()) {
        std::vector<std::string> by_status;
        size_t unreadable_count = 0;
        for (const auto& [status, count] : unreadable) {
            by_status.push_back(fmt::format("{}: {}", static_cast<u16>(status), count));
            unreadable_count += count;
        }
        LOG_WARNING(Frontend,
                    "{} of the {} loose firmware NCAs could not be read (status: count: {}), {} "
                    "of them with a header that decrypted fine; their titles are left "
                    "unregistered. Without a header: status 12 means it did not decrypt to "
                    "NCA3 with the installed header key, 14 that no header key is installed; a "
                    "decrypted magic that is not NCA3 means the dump is encrypted with another "
                    "console's keys (Switch 2 firmware under Switch 1 keys) or is not an NCA. "
                    "With a header: the emulator could not open one of its sections (keys older "
                    "than the firmware, or a section format it does not support)",
                    unreadable_count, seen, fmt::join(by_status, ", "), header_ok_unreadable);
        if (probed > 0) {
            LOG_WARNING(Frontend,
                        "Decrypted headers of {} of them: {} hold a system title id, {} the NCA "
                        "magic. {}",
                        probed, probed_title_ids, probed_nca_magic,
                        probed_title_ids + probed_nca_magic > 0
                            ? "The installed header key is the right one and the header layout "
                              "is new: the reader can be taught it."
                            : "Nothing of an NCA is in place, so the dump is encrypted with "
                              "another console's header key (Switch 2 firmware is, with Switch 2 "
                              "keys), and nothing reads it without those keys.");
        }
    }

    if (records_by_title.empty()) {
        return 0;
    }

    auto meta_dir = registered_dir->CreateDirectoryRelative("yuzu_meta");
    if (meta_dir == nullptr) {
        LOG_ERROR(Frontend, "Could not create the yuzu_meta directory to register firmware");
        return 0;
    }

    size_t registered = 0;
    for (auto& [title_id, records] : records_by_title) {
        // Two byte-identical NCAs can appear under different names; keep one record per
        // NCA id and record type.
        std::sort(records.begin(), records.end(),
                  [](const FileSys::ContentRecord& lhs, const FileSys::ContentRecord& rhs) {
                      if (lhs.nca_id != rhs.nca_id) {
                          return lhs.nca_id < rhs.nca_id;
                      }
                      return static_cast<u8>(lhs.type) < static_cast<u8>(rhs.type);
                  });
        records.erase(std::unique(records.begin(), records.end(),
                                  [](const FileSys::ContentRecord& lhs,
                                     const FileSys::ContentRecord& rhs) {
                                      return lhs.nca_id == rhs.nca_id && lhs.type == rhs.type;
                                  }),
                      records.end());

        FileSys::CNMTHeader header{};
        header.title_id = title_id;
        header.title_version = 0; // Unknown from loose NCAs; the SystemVersion archive carries it.
        header.type = FileSys::TitleType::SystemUpdate;
        header.table_offset = 0; // No optional header for SystemUpdate; records follow the header.
        header.number_content_entries = static_cast<u16>(records.size());
        header.number_meta_entries = 0;
        header.attributes = 0;
        header.is_committed = 0;
        header.required_download_system_version = 0;

        FileSys::CNMT cnmt(header, FileSys::OptionalHeader{0, 0}, std::move(records), {});
        const std::string filename = fmt::format("SystemUpdate_{:016x}.cnmt", title_id);
        if (auto existing = meta_dir->GetFile(filename); existing != nullptr) {
            // Merge with what a previous install wrote (same rule as the normal install path).
            FileSys::CNMT old_cnmt(existing);
            if (old_cnmt.UnionRecords(cnmt)) {
                const auto merged = old_cnmt.Serialize();
                existing->Resize(0);
                existing->Resize(merged.size());
                existing->WriteBytes(merged);
            }
        } else {
            const auto buffer = cnmt.Serialize();
            auto created = meta_dir->CreateFile(filename);
            if (created == nullptr) {
                LOG_ERROR(Frontend, "Could not create {} in yuzu_meta", filename);
                continue;
            }
            created->Resize(buffer.size());
            created->WriteBytes(buffer);
        }

        ++registered;
    }

    LOG_INFO(Frontend, "Synthesized yuzu_meta for {} firmware titles from the copied NCAs",
             registered);
    return registered;
}

} // namespace

size_t RecoverUnregisteredFirmware() {
    if (!QtCommon::system || !QtCommon::vfs) {
        return 0;
    }
    auto& fsc = QtCommon::system->GetFileSystemController();
    if (fsc.GetSystemNANDContents() == nullptr || fsc.GetSystemNANDContentDirectory() == nullptr) {
        return 0;
    }

    // The host folder behind nand/system/Contents/registered, as the NAND root is opened in
    // filesystem.cpp.
    const std::filesystem::path registered_dir =
        std::filesystem::path{Common::FS::GetEdenPathString(Common::FS::EdenPath::NANDDir)} /
        "system" / "Contents" / "registered";
    std::vector<std::filesystem::path> ncas;
    std::error_code ec;
    for (std::filesystem::directory_iterator it{registered_dir, ec}, end; !ec && it != end;
         it.increment(ec)) {
        if (it->is_regular_file(ec) && it->path().extension() == ".nca") {
            ncas.push_back(it->path());
        }
    }
    if (ncas.empty()) {
        return 0;
    }

    const size_t registered = RegisterFirmwareMetaFromLooseNcas(
        fsc.GetSystemNANDContentDirectory()->GetDirectoryRelative("registered"), ncas);
    if (registered > 0) {
        fsc.CreateFactories(*QtCommon::vfs, true);
        LOG_INFO(Frontend,
                 "Registered {} firmware titles from NCAs in NAND that were unreadable when they "
                 "were installed",
                 registered);
    }
    return registered;
}

bool CheckGameFirmware(u64 program_id) {
    if (FirmwareManager::GameRequiresFirmware(program_id) &&
        !FirmwareManager::CheckFirmwarePresence(*system)) {
        auto result = QtCommon::Frontend::Warning(
            tr("Game Requires Firmware"),
            tr("This game may require firmware to function properly, and you don't have any installed. "
                "Please install firmware before launching, or press \"OK\" to launch anyways."),
            QtCommon::Frontend::Ok | QtCommon::Frontend::Cancel);

        return result == QtCommon::Frontend::Ok;
    }

    return true;
}

void InstallFirmware(const QString& location, bool recursive) {
    // Initialize a progress dialog.
    auto progress =
        QtCommon::Frontend::newProgressDialog(tr("Installing Firmware..."), tr("Cancel"), 0, 100);
    progress->show();

    QGuiApplication::processEvents();

    // Declare progress callback.
    auto callback = [&](size_t total_size, size_t processed_size) {
        QGuiApplication::processEvents();
        progress->setValue(static_cast<int>((processed_size * 100) / total_size));
        return progress->wasCanceled();
    };

    QString failedTitle = tr("Firmware Install Failed");
    QString successTitle = tr("Firmware Install Succeeded");
    QString copiedTitle = tr("Firmware Files Installed");
    QtCommon::Frontend::Icon icon;
    FirmwareInstallResult result;
    FirmwareManager::FirmwarePlatform package_platform = FirmwareManager::FirmwarePlatform::None;

    const auto ShowMessage = [&]() {
        const QString& title =
            result == FirmwareInstallResult::CopiedUnreadable ? copiedTitle : failedTitle;
        QString text = GetFirmwareInstallResultString(result);
        if (result == FirmwareInstallResult::CopiedUnreadable) {
            text = text.arg(DescribePackagePlatform(package_platform));
        }
        QtCommon::Frontend::ShowMessage(icon, title, text);
    };

    // Keys decide what the install can read back, never whether the files are copied: the NCAs
    // land in NAND either way, and the catalogue is rebuilt from them once keys are installed.
    const bool keys_present = ContentManager::AreKeysPresent();
    LOG_INFO(Frontend, "Installing firmware from {} (decryption keys {})", location.toStdString(),
             keys_present ? "installed" : "not installed");

    // Check for a reasonable number of .nca files (don't hardcode them, just see if there's some in
    // there.)
    std::filesystem::path firmware_source_path = location.toStdString();
    if (!Common::FS::IsDir(firmware_source_path)) {
        return;
    }

    std::vector<std::filesystem::path> out;
    // The plaintext meta (.cnmt) files beside the .cnmt.nca ones, as the Ryujinx package layout
    // has them: their title ids need no keys.
    std::vector<std::filesystem::path> metas;
    const Common::FS::DirEntryCallable dir_callback =
        [&out, &metas](const std::filesystem::directory_entry& entry) {
            const auto extension = entry.path().extension();
            if (extension == ".nca") {
                out.emplace_back(entry.path());
            } else if (extension == ".cnmt") {
                metas.emplace_back(entry.path());
            }

            return true;
        };

    callback(100, 10);

    if (recursive) {
        Common::FS::IterateDirEntriesRecursively(firmware_source_path, dir_callback,
                                                 Common::FS::DirEntryFilter::File);
    } else {
        Common::FS::IterateDirEntries(firmware_source_path, dir_callback,
                                      Common::FS::DirEntryFilter::File);
    }

    if (out.size() <= 0) {
        result = FirmwareInstallResult::NoNCAs;
        icon = QtCommon::Frontend::Icon::Warning;
        ShowMessage();
        return;
    }

    // The platform byte of the title ids in the plaintext meta files names the console even when
    // no key can read the NCAs; the catalogue's answer replaces it when the NCAs do read.
    size_t package_titles = 0;
    bool package_switch1 = false;
    bool package_switch2 = false;
    for (const auto& meta_path : metas) {
        const auto meta_file = vfs->OpenFile(meta_path.generic_string(), FileSys::OpenMode::Read);
        if (meta_file == nullptr) {
            continue;
        }
        const FileSys::CNMT cnmt{meta_file};
        switch (FirmwareManager::GetTitlePlatform(cnmt.GetTitleID())) {
        case FirmwareManager::FirmwarePlatform::Switch1:
            package_switch1 = true;
            ++package_titles;
            break;
        case FirmwareManager::FirmwarePlatform::Switch2:
            package_switch2 = true;
            ++package_titles;
            break;
        default:
            break;
        }
    }
    if (package_switch1 && package_switch2) {
        package_platform = FirmwareManager::FirmwarePlatform::Both;
    } else if (package_switch1) {
        package_platform = FirmwareManager::FirmwarePlatform::Switch1;
    } else if (package_switch2) {
        package_platform = FirmwareManager::FirmwarePlatform::Switch2;
    }
    const std::string_view package_platform_name =
        FirmwareManager::GetFirmwarePlatformName(package_platform);
    // A decrypted package (plaintext DNCA headers, as converters write them) reads with no keys
    // at all; only one that does not deserves the "nothing will be catalogued" warning.
    bool package_readable_keyless = false;
    if (!keys_present) {
        for (const auto& nca_path : out) {
            const auto probe_file =
                vfs->OpenFile(nca_path.generic_string(), FileSys::OpenMode::Read);
            if (probe_file == nullptr) {
                continue;
            }
            const FileSys::NCA probe{probe_file};
            if (probe.GetStatus() == Loader::ResultStatus::Success) {
                package_readable_keyless = true;
                break;
            }
        }
    }
    LOG_INFO(Frontend, "Firmware package: {} NCAs, {} meta files, {} system titles ({}), {}",
             out.size(), metas.size(), package_titles,
             package_platform_name.empty() ? std::string_view{"platform unknown"}
                                           : package_platform_name,
             package_readable_keyless ? "readable without keys" : "needs decryption keys");
    if (!keys_present && !package_readable_keyless) {
        LOG_WARNING(Frontend,
                    "No decryption keys installed: the firmware NCAs will be copied without being "
                    "catalogued; install keys and the firmware will be picked up");
    }

    // Locate and erase the content of nand/system/Content/registered/*.nca, if any.
    auto sysnand_content_vdir = system->GetFileSystemController().GetSystemNANDContentDirectory();
    if (sysnand_content_vdir->IsWritable() &&
        !sysnand_content_vdir->CleanSubdirectoryRecursive("registered")) {
        result = FirmwareInstallResult::FailedDelete;
        icon = QtCommon::Frontend::Icon::Critical;
        ShowMessage();
        return;
    }

    LOG_INFO(Frontend,
             "Cleaned nand/system/Content/registered folder in preparation for new firmware.");

    callback(100, 20);

    auto firmware_vdir = sysnand_content_vdir->GetDirectoryRelative("registered");

    bool success = true;
    int i = 0;
    for (const auto& firmware_src_path : out) {
        i++;
        auto firmware_src_vfile =
            vfs->OpenFile(firmware_src_path.generic_string(), FileSys::OpenMode::Read);
        auto firmware_dst_vfile =
            firmware_vdir->CreateFileRelative(firmware_src_path.filename().string());

        if (!VfsRawCopy(firmware_src_vfile, firmware_dst_vfile)) {
            LOG_ERROR(Frontend, "Failed to copy firmware file {} to {} in registered folder!",
                      firmware_src_path.generic_string(), firmware_src_path.filename().string());
            success = false;
        }

        if (callback(100, 20 + static_cast<int>(((i) / static_cast<float>(out.size())) * 70.0))) {
            result = FirmwareInstallResult::FailedCorrupted;
            icon = QtCommon::Frontend::Icon::Warning;
            ShowMessage();
            return;
        }
    }

    if (!success) {
        result = FirmwareInstallResult::FailedCopy;
        icon = QtCommon::Frontend::Icon::Critical;
        ShowMessage();
        return;
    }

    // Re-create the content providers so the newly placed firmware files are catalogued.
    system->GetFileSystemController().CreateFactories(*vfs, true);

    // A dump whose meta (.cnmt) NCAs cannot be opened — keys older than the firmware, or a dump
    // without meta NCAs at all — leaves the fresh catalogue empty; verification below would then
    // check nothing and the install would look healthy while staying invisible to the system.
    // Register the copied NCAs ourselves in that case.
    if (const auto* bis_contents = system->GetFileSystemController().GetSystemNANDContents();
        bis_contents != nullptr && bis_contents->ListEntriesFilter().empty()) {
        LOG_WARNING(Frontend,
                    "The copied firmware could not be catalogued (no readable meta NCAs); "
                    "synthesizing registration records from the copied NCAs");
        if (RegisterFirmwareMetaFromLooseNcas(firmware_vdir, out) > 0) {
            system->GetFileSystemController().CreateFactories(*vfs, true);
        }
    }

    auto VerifyFirmwareCallback = [&](size_t total_size, size_t processed_size) {
        QGuiApplication::processEvents();
        progress->setValue(90 + static_cast<int>((processed_size * 10) / total_size));
        return progress->wasCanceled();
    };

    auto results = ContentManager::VerifyInstalledContents(*QtCommon::system, *QtCommon::provider,
                                                           VerifyFirmwareCallback, true);

    if (results.size() > 0) {
        const auto failed_names =
            QString::fromStdString(fmt::format("{}", fmt::join(results, "\n")));
        progress->close();
        QtCommon::Frontend::Critical(
            tr("Firmware integrity verification failed!"),
            tr("Verification failed for the following files:\n\n%1").arg(failed_names));
        return;
    }

    progress->close();
    QGuiApplication::processEvents();

    const auto pair = FirmwareManager::GetFirmwareVersion(*system);
    const auto firmware_data = pair.first;
    const std::string display_version(firmware_data.display_version.data());
    // Every system title id carries the platform byte, so the catalogue built from the dump says
    // whether this is the Switch 1 or the Switch 2 inventory; the user should not have to guess.
    // Nothing readable: the plaintext meta files of the package still name it.
    auto platform = FirmwareManager::GetFirmwarePlatform(*system);
    if (platform == FirmwareManager::FirmwarePlatform::None) {
        platform = package_platform;
    }
    const std::string platform_name(FirmwareManager::GetFirmwarePlatformName(platform));

    if (pair.second.IsError() || !FirmwareManager::CheckFirmwarePresence(*system)) {
        LOG_WARNING(Frontend,
                    "The firmware files were copied{}, but no readable firmware could be found "
                    "afterwards (decryption keys {}); the catalogue is rebuilt from the copied "
                    "NCAs once keys that can read them are installed. A dump none of whose "
                    "NCAs decrypt with the installed header key is encrypted with another "
                    "console's keys: Switch 2 firmware needs keys dumped from a Switch 2, which "
                    "a Switch 1 prod.keys does not contain",
                    package_titles > 0
                        ? fmt::format(" ({}: {} system titles)", platform_name, package_titles)
                        : std::string{},
                    keys_present ? "installed" : "not installed");
        result = FirmwareInstallResult::CopiedUnreadable;
        icon = QtCommon::Frontend::Icon::Warning;
        ShowMessage();
        return;
    }

    LOG_INFO(Frontend, "Installed firmware version {} ({})", display_version,
             platform_name.empty() ? "platform unknown" : platform_name);

    result = FirmwareInstallResult::Success;
    QtCommon::Frontend::Information(
        successTitle,
        GetFirmwareInstallResultString(result).arg(platform_name.empty()
                                                       ? QString::fromStdString(display_version)
                                                       : QString::fromStdString(fmt::format(
                                                             "{} ({})", display_version,
                                                             platform_name))));
}

QString UnzipFirmwareToTmp(const QString& location) {
    namespace fs = std::filesystem;
    fs::path tmp{fs::temp_directory_path() / "eden" / "firmware"};
    std::error_code ec;
    fs::remove_all(tmp, ec);
    if (!fs::create_directories(tmp, ec)) {
        return QString();
    }

    QString qCacheDir = QString::fromStdString(tmp.string());

    QFile zip(location);

    // TODO(crueter): use QtCompress
    QStringList result = JlCompress::extractDir(&zip, qCacheDir);
    if (result.isEmpty()) {
        return QString();
    }

    return qCacheDir;
}

// Content //
void VerifyGameContents(const std::string& game_path) {
    auto progress =
        QtCommon::Frontend::newProgressDialog(tr("Verifying integrity..."), tr("Cancel"), 0, 100);
    progress->show();

    QGuiApplication::processEvents();

    const auto callback = [&](size_t total_size, size_t processed_size) {
        QGuiApplication::processEvents();
        progress->setValue(static_cast<int>((processed_size * 100) / total_size));
        return progress->wasCanceled();
    };

    const auto result = ContentManager::VerifyGameContents(*system, game_path, callback);

    switch (result) {
    case ContentManager::GameVerificationResult::Success:
        QtCommon::Frontend::Information(rootObject, tr("Integrity verification succeeded!"),
                                        tr("The operation completed successfully."));
        break;
    case ContentManager::GameVerificationResult::Failed:
        QtCommon::Frontend::Critical(rootObject, tr("Integrity verification failed!"),
                                     tr("File contents may be corrupt or missing."));
        break;
    case ContentManager::GameVerificationResult::NotImplemented:
        QtCommon::Frontend::Warning(
            rootObject, tr("Integrity verification couldn't be performed"),
            tr("Firmware installation cancelled, firmware may be in a bad state or corrupted. "
               "File contents could not be checked for validity."));
    }
}

void InstallKeys() {
    const QString key_source_location = QtCommon::Frontend::GetOpenFileName(
        tr("Select Dumped Keys Location"), {}, QStringLiteral("Decryption Keys (*.keys)"), {});

    if (key_source_location.isEmpty())
        return;

    FirmwareManager::KeyInstallResult result =
        FirmwareManager::InstallKeys(key_source_location.toStdString(), "keys");

    system->GetFileSystemController().CreateFactories(*QtCommon::vfs);

    const QString resMsg = GetKeyInstallResultString(result);
    switch (result) {
    case FirmwareManager::KeyInstallResult::Success:
        QtCommon::Frontend::Information(tr("Decryption Keys install succeeded"), resMsg);
        break;
    default:
        QtCommon::Frontend::Critical(tr("Decryption Keys install failed"), resMsg);
        break;
    }
}

void VerifyInstalledContents() {
    // Initialize a progress dialog.
    auto progress =
        QtCommon::Frontend::newProgressDialog(tr("Verifying integrity..."), tr("Cancel"), 0, 100);
    progress->show();

    QGuiApplication::processEvents();

    // Declare progress callback.
    auto QtProgressCallback = [&](size_t total_size, size_t processed_size) {
        QGuiApplication::processEvents();
        progress->setValue(static_cast<int>((processed_size * 100) / total_size));
        return progress->wasCanceled();
    };

    const std::vector<std::string> result = ContentManager::VerifyInstalledContents(
        *QtCommon::system, *QtCommon::provider, QtProgressCallback);

    progress->close();

    if (result.empty()) {
        QtCommon::Frontend::Information(tr("Integrity verification succeeded!"),
                                        tr("The operation completed successfully."));
    } else {
        const auto failed_names =
            QString::fromStdString(fmt::format("{}", fmt::join(result, "\n")));
        QtCommon::Frontend::Critical(
            tr("Integrity verification failed!"),
            tr("Verification failed for the following files:\n\n%1").arg(failed_names));
    }
}

void FixProfiles() {
    // Reset user save files after config is initialized and migration is done.
    // Doing it at init time causes profiles to read from the wrong place entirely if NAND dir is
    // not default
    // TODO: better solution
    system->GetProfileManager().ResetUserSaveFile();
    std::vector<std::string> orphaned = system->GetProfileManager().FindOrphanedProfiles();
    std::vector<std::string> good = system->GetProfileManager().FindGoodProfiles();

    // no orphaned dirs--all good :)
    if (orphaned.empty())
        return;

    // otherwise, let the user know
    QString qorphaned;

    // max. of 8 orphaned profiles is fair, I think
    // 36 = 32 (UUID) + 4 (<br>)
    qorphaned.reserve(8 * 36);

    for (const std::string& s : orphaned) {
        qorphaned = qorphaned % QStringLiteral("<br>") % QString::fromStdString(s);
    }

    QString qgood;

    // max. of 8 good profiles is fair, I think
    // 36 = 32 (UUID) + 4 (<br>)
    qgood.reserve(8 * 36);

    for (const std::string& s : good) {
        qgood = qgood % QStringLiteral("<br>") % QString::fromStdString(s);
    }

    QtCommon::Frontend::Critical(
        tr("Orphaned Profiles Detected!"),
        tr("UNEXPECTED BAD THINGS MAY HAPPEN IF YOU DON'T READ THIS!<br>"
           "Eden has detected the following save directories with no attached profile:<br>"
           "%1<br><br>"
           "The following profiles are valid:<br>"
           "%2<br><br>"
           "Click \"OK\" to open your save folder and fix up your profiles.<br>"
           "Hint: copy the contents of the largest or last-modified folder elsewhere, "
           "delete all orphaned profiles, and move your copied contents to the good "
           "profile.<br><br>"
           "Still confused? See the <a "
           "href='https://github.com/2archiver/Veshiru/blob/main/docs/user/"
           "Orphaned.md'>help page</a>.<br>")
            .arg(qorphaned, qgood));

    QtCommon::Game::OpenSaveFolder();
}

void ClearDataDir(FrontendCommon::DataManager::DataDir dir, const std::string& user_id) {
    using namespace QtCommon::Frontend;
    auto result = Warning(tr("Really clear data?"), tr("Important data may be lost!"), Yes | No);

    if (result != Yes)
        return;

    result = Warning(tr("Are you REALLY sure?"),
                     tr("Once deleted, your data will NOT come back!\n"
                        "Only do this if you're 100% sure you want to delete this data."),
                     Yes | No);

    if (result != Yes)
        return;

    auto dialog = newProgressDialog(tr("Clearing..."), QString(), 0, 0);
    dialog->show();

    FrontendCommon::DataManager::ClearDir(dir, user_id);

    dialog->close();
}

void ExportDataDir(FrontendCommon::DataManager::DataDir data_dir, const std::string& user_id,
                   const QString& name, std::function<void()> callback) {
    using namespace QtCommon::Frontend;
    const std::string dir = FrontendCommon::DataManager::GetDataDirString(data_dir, user_id);

    const QString zip_dump_location = GetSaveFileName(
        tr("Select Export Location"), tr("%1.zip").arg(name), tr("Zipped Archives (*.zip)"));

    if (zip_dump_location.isEmpty())
        return;

    auto progress = QtCommon::Frontend::newProgressDialogPtr(
        tr("Exporting data. This may take a while..."), tr("Cancel"), 0, 100);

    progress->setTitle(tr("Exporting"));
    progress->show();

    auto progress_callback = [=](size_t total_size, size_t processed_size) {
        QMetaObject::invokeMethod(
            progress, "setValue", Qt::DirectConnection,
            Q_ARG(int, static_cast<int>((processed_size * 100) / total_size)));
        return !progress->wasCanceled();
    };

    QFuture<bool> future = QtConcurrent::run([=]() {
        return QtCommon::Compress::compressDir(zip_dump_location, QString::fromStdString(dir),
                                               QtCommon::Compress::Options(), progress_callback);
    });

    QFutureWatcher<bool>* watcher = new QFutureWatcher<bool>(rootObject);

    QObject::connect(watcher, &QFutureWatcher<bool>::finished, rootObject, [=]() {
        progress->close();

        if (watcher->result()) {
            Information(tr("Exported Successfully"), tr("Data was exported successfully."));
        } else if (progress->wasCanceled()) {
            Information(tr("Export Cancelled"), tr("Export was cancelled by the user."));
        } else {
            Critical(
                tr("Export Failed"),
                tr("Ensure you have write permissions on the targeted directory and try again."));
        }

        progress->deleteLater();
        watcher->deleteLater();
        if (callback)
            callback();
    });

    watcher->setFuture(future);
}

void ImportDataDir(FrontendCommon::DataManager::DataDir data_dir, const std::string& user_id,
                   std::function<void()> callback) {
    const std::string dir = FrontendCommon::DataManager::GetDataDirString(data_dir, user_id);

    using namespace QtCommon::Frontend;

    const QString zip_dump_location =
        GetOpenFileName(tr("Select Import Location"), {}, tr("Zipped Archives (*.zip)"));

    if (zip_dump_location.isEmpty())
        return;

    StandardButton button =
        Warning(tr("Import Warning"),
                tr("All previous data in this directory will be deleted. Are you sure you wish to "
                   "proceed?"),
                StandardButton::Yes | StandardButton::No);

    if (button != QtCommon::Frontend::Yes)
        return;

    QtProgressDialog* progress =
        newProgressDialogPtr(tr("Importing data. This may take a while..."), tr("Cancel"), 0, 100);

    progress->setTitle(tr("Importing"));
    progress->show();

    // to prevent GUI mangling we have to run this in a thread as well
    QFuture<bool> delete_future = QtConcurrent::run([=]() {
        FrontendCommon::DataManager::ClearDir(data_dir, user_id);
        return !progress->wasCanceled();
    });

    QFutureWatcher<bool>* delete_watcher = new QFutureWatcher<bool>(rootObject);
    delete_watcher->setFuture(delete_future);

    QObject::connect(delete_watcher, &QFutureWatcher<bool>::finished, rootObject, [=]() {
        auto progress_callback = [=](size_t total_size, size_t processed_size) {
            QMetaObject::invokeMethod(
                progress, "setValue", Qt::DirectConnection,
                Q_ARG(int, static_cast<int>((processed_size * 100) / total_size)));
            return !progress->wasCanceled();
        };

        QFuture<bool> future = QtConcurrent::run([=]() {
            return !QtCommon::Compress::extractDir(zip_dump_location, QString::fromStdString(dir),
                                                   progress_callback)
                        .empty();
        });

        QFutureWatcher<bool>* watcher = new QFutureWatcher<bool>(rootObject);

        QObject::connect(watcher, &QFutureWatcher<bool>::finished, rootObject, [=]() {
            progress->close();

            // this sucks
            if (watcher->result()) {
                Information(tr("Imported Successfully"), tr("Data was imported successfully."));
            } else if (progress->wasCanceled()) {
                Information(tr("Import Cancelled"), tr("Import was cancelled by the user."));
            } else {
                Critical(tr("Import Failed"),
                         tr("Ensure you have read permissions on the targeted directory and try "
                            "again."));
            }

            progress->deleteLater();
            watcher->deleteLater();
            if (callback)
                callback();
        });

        watcher->setFuture(future);
    });
}

void InstallFirmware() {
    const QString firmware_source_location =
        QtCommon::Frontend::GetExistingDirectory(tr("Select Dumped Firmware Source Location"), {});

    if (!firmware_source_location.isEmpty())
        QtCommon::Content::InstallFirmware(firmware_source_location, false);
}

void InstallFirmwareZip() {
    const QString firmware_zip_location = QtCommon::Frontend::GetOpenFileName(
        tr("Select Dumped Firmware ZIP"), {}, tr("Zipped Archives (*.zip)"));

    if (firmware_zip_location.isEmpty())
        return;

    const QString qCacheDir = QtCommon::Content::UnzipFirmwareToTmp(firmware_zip_location);

    // In this case, it has to be done recursively, since sometimes people
    // will pack it into a subdirectory after dumping
    if (!qCacheDir.isEmpty()) {
        QtCommon::Content::InstallFirmware(qCacheDir, true);
        std::error_code ec;
        std::filesystem::remove_all(std::filesystem::temp_directory_path() / "eden" / "firmware",
                                    ec);

        if (ec) {
            QtCommon::Frontend::Warning(
                tr("Firmware cleanup failed"),
                tr("Failed to clean up extracted firmware cache.\n"
                   "Check write permissions in the system temp directory and try "
                   "again.\nOS reported error: %1")
                    .arg(QString::fromStdString(ec.message())));
        }
    }
}

void configureFilesystemProvider(const std::string& filepath) {
    // Ensure all NCAs are registered before launching the game
    const auto file = QtCommon::vfs->OpenFile(filepath, FileSys::OpenMode::Read);
    if (!file) {
        return;
    }

    auto loader = Loader::GetLoader(*QtCommon::system, file);
    if (!loader) {
        return;
    }

    const auto file_type = loader->GetFileType();
    if (file_type == Loader::FileType::Unknown || file_type == Loader::FileType::Error) {
        return;
    }

    u64 program_id = 0;
    const auto res2 = loader->ReadProgramId(program_id);
    if (res2 == Loader::ResultStatus::Success && file_type == Loader::FileType::NCA) {
        QtCommon::provider->AddEntry(FileSys::TitleType::Application,
                                     FileSys::GetCRTypeFromNCAType(FileSys::NCA{file}.GetType()),
                                     program_id, file);
    } else if (res2 == Loader::ResultStatus::Success &&
               (file_type == Loader::FileType::XCI || file_type == Loader::FileType::NSP)) {
        const auto nsp = file_type == Loader::FileType::NSP
                             ? std::make_shared<FileSys::NSP>(file)
                             : FileSys::XCI{file}.GetSecurePartitionNSP();
        for (const auto& title : nsp->GetNCAs()) {
            for (const auto& entry : title.second) {
                QtCommon::provider->AddEntry(entry.first.first, entry.first.second, title.first,
                                             entry.second->GetBaseFile());
            }
        }
    } else if (file_type == Loader::FileType::NUP) {
        void(QtCommon::provider->AddEntriesFromContainer(file, true));
    } else if (file_type == Loader::FileType::NX) {
        static_cast<Loader::AppLoader_NX&>(*loader).RegisterContent(*QtCommon::provider, false);
    }
}

namespace {

bool IsHomeMenuCandidatePath(const QFileInfo& info) {
    const QString ext = info.suffix().toLower();
    if (ext == QStringLiteral("nup") || ext == QStringLiteral("nx") ||
        ext == QStringLiteral("nsp") || ext == QStringLiteral("nsz") ||
        ext == QStringLiteral("xci") || ext == QStringLiteral("xcz") ||
        ext == QStringLiteral("nro") || ext == QStringLiteral("nca")) {
        return true;
    }
    return ext.isEmpty() && info.fileName() == QStringLiteral("main");
}

void RegisterFileForHomeMenu(const QString& qpath) {
    const std::string filepath = QDir::toNativeSeparators(qpath).toStdString();
    const auto file = QtCommon::vfs->OpenFile(filepath, FileSys::OpenMode::Read);
    if (!file) {
        return;
    }

    const auto file_type = Loader::IdentifyFile(file);
    if (file_type == Loader::FileType::Unknown || file_type == Loader::FileType::Error) {
        return;
    }

    if (file_type == Loader::FileType::NUP || file_type == Loader::FileType::NSP ||
        file_type == Loader::FileType::NSZ || file_type == Loader::FileType::XCI ||
        file_type == Loader::FileType::XCZ) {
        void(QtCommon::provider->AddEntriesFromContainer(file, false));
        return;
    }

    auto loader = Loader::GetLoader(*QtCommon::system, file);
    if (!loader) {
        return;
    }

    if (file_type == Loader::FileType::NX) {
        std::vector<u64> ids;
        if (loader->ReadProgramIds(ids) == Loader::ResultStatus::Success && ids.size() > 1) {
            for (const u64 id : ids) {
                Loader::AppLoader_NX app_loader{*QtCommon::system, file, id};
                app_loader.RegisterContent(*QtCommon::provider, true);
            }
        } else {
            static_cast<Loader::AppLoader_NX&>(*loader).RegisterContent(*QtCommon::provider, true);
        }
        return;
    }

    u64 program_id = 0;
    if (loader->ReadProgramId(program_id) != Loader::ResultStatus::Success ||
        Service::AM::IsSystemAppletProgramId(program_id) || (program_id & 0xFFFULL) != 0) {
        return;
    }

    if (file_type == Loader::FileType::NCA) {
        const FileSys::NCA nca{file};
        if (nca.GetStatus() == Loader::ResultStatus::Success) {
            QtCommon::provider->AddEntry(FileSys::TitleType::Application,
                                         FileSys::GetCRTypeFromNCAType(nca.GetType()), program_id,
                                         file);
            if (nca.GetType() == FileSys::NCAContentType::Program) {
                QtCommon::provider->SetApplicationInfo(program_id,
                                                       FileSys::ManualApplicationInfo{
                                                           .launch_path = filepath,
                                                           .version = 0,
                                                           .occupied_size = file->GetSize(),
                                                       });
            }
        }
        return;
    }

    if (file_type == Loader::FileType::NRO ||
        file_type == Loader::FileType::DeconstructedRomDirectory) {
        FileSys::NACP nacp{};
        const bool has_nacp = loader->ReadControlData(nacp) == Loader::ResultStatus::Success;
        std::string title;
        if (loader->ReadTitle(title) != Loader::ResultStatus::Success || title.empty()) {
            title = Common::ArtworkCache::ReadSidecarTitle(program_id);
        }
        if (title.empty()) {
            const QFileInfo info{qpath};
            if (file_type == Loader::FileType::DeconstructedRomDirectory) {
                QDir dir = info.dir();
                if (dir.dirName().compare(QStringLiteral("exefs"), Qt::CaseInsensitive) == 0) {
                    dir.cdUp();
                }
                title = dir.dirName().toStdString();
            } else {
                title = info.completeBaseName().toStdString();
            }
        }
        std::string version;
        (void)loader->ReadDisplayVersion(version);
        std::vector<u8> icon;
        if (loader->ReadIcon(icon) != Loader::ResultStatus::Success || icon.empty()) {
            icon = Common::ArtworkCache::ReadCachedArtwork(program_id);
        }
        QtCommon::provider->RegisterApplicationEntry(
            program_id, file, has_nacp ? nacp.raw : FileSys::RawNACP{}, icon, title, {}, version,
            0, filepath, file->GetSize());
    }
}

} // namespace

void PopulateProviderForHomeMenu() {
    if (!QtCommon::provider || !QtCommon::vfs || !QtCommon::system) {
        return;
    }
    for (const auto& game_dir : UISettings::values.game_dirs) {
        if (game_dir.path.empty() || game_dir.path == "SDMC" || game_dir.path == "UserNAND" ||
            game_dir.path == "SysNAND") {
            continue;
        }
        const QString root = QString::fromStdString(game_dir.path);
        if (!QDir(root).exists()) {
            continue;
        }
        const auto flags = game_dir.deep_scan ? QDirIterator::Subdirectories
                                              : QDirIterator::NoIteratorFlags;
        QDirIterator it(root, QDir::Files | QDir::Readable | QDir::NoDotAndDotDot, flags);
        QStringList paths;
        while (it.hasNext()) {
            const QString next = it.next();
            if (IsHomeMenuCandidatePath(it.fileInfo())) {
                paths.push_back(next);
            }
        }
        paths.sort();
        for (const QString& path : paths) {
            RegisterFileForHomeMenu(path);
        }
    }
}

} // namespace QtCommon::Content
