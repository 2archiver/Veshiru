// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>

#include "common/artwork_cache.h"
#include "common/fs/fs.h"
#include "common/fs/fs_util.h"
#include "common/fs/path_util.h"
#include "common/settings.h"
#include "core/core.h"
#include "core/file_sys/card_image.h"
#include "core/file_sys/content_archive.h"
#include "core/file_sys/control_metadata.h"
#include "core/file_sys/fs_filesystem.h"
#include "core/file_sys/nca_metadata.h"
#include "core/file_sys/patch_manager.h"
#include "core/file_sys/registered_cache.h"
#include "core/file_sys/submission_package.h"
#include "core/loader/loader.h"
#include "core/loader/nup.h"
#include "core/loader/nx.h"

#include "qt_common/config/uisettings.h"
#include "qt_common/game_list/game_version.h"
#include "qt_common/game_list/parse_cache.h"
#include "qt_common/qt_common.h"

#include "qt_common/game_list/game_list_p.h"
#include "qt_common/util/boxart.h"

#include "qt_common/game_list/model.h"
#include "qt_common/game_list/discovery.h"
#include "qt_common/game_list/worker.h"

namespace {

struct PendingRow {
    explicit PendingRow(QList<QStandardItem*> row) : items{std::move(row)} {}
    PendingRow(const PendingRow&) = delete;
    QList<QStandardItem*> items;
    ~PendingRow() {
        qDeleteAll(items);
    }
    QList<QStandardItem*> Release() {
        return std::exchange(items, {});
    }
};

QString GetGameListCachedObject(const std::string& filename, const std::string& ext,
                                const std::function<QString()>& generator) {
    if (!UISettings::values.cache_game_list || filename == "0000000000000000") {
        return generator();
    }

    const auto path =
        Common::FS::PathToUTF8String(Common::FS::GetEdenPath(Common::FS::EdenPath::CacheDir) /
                                     "game_list" / fmt::format("{}.{}", filename, ext));

    void(Common::FS::CreateParentDirs(path));

    if (!Common::FS::Exists(path)) {
        const auto str = generator();

        QFile file{QString::fromStdString(path)};
        if (file.open(QFile::WriteOnly)) {
            file.write(str.toUtf8());
        }

        return str;
    }

    QFile file{QString::fromStdString(path)};
    if (file.open(QFile::ReadOnly)) {
        return QString::fromUtf8(file.readAll());
    }

    return generator();
}

std::pair<std::vector<u8>, std::string> GetGameListCachedObject(
    const std::string& filename, const std::string& ext,
    const std::function<std::pair<std::vector<u8>, std::string>()>& generator) {
    if (!UISettings::values.cache_game_list || filename == "0000000000000000") {
        return generator();
    }

    const auto game_list_dir =
        Common::FS::GetEdenPath(Common::FS::EdenPath::CacheDir) / "game_list";
    const auto jpeg_name = fmt::format("{}.jpeg", filename);
    const auto app_name = fmt::format("{}.appname.txt", filename);

    const auto path1 = Common::FS::PathToUTF8String(game_list_dir / jpeg_name);
    const auto path2 = Common::FS::PathToUTF8String(game_list_dir / app_name);

    void(Common::FS::CreateParentDirs(path1));

    if (!Common::FS::Exists(path1) || !Common::FS::Exists(path2)) {
        const auto [icon, nacp] = generator();

        QFile file1{QString::fromStdString(path1)};
        if (!file1.open(QFile::WriteOnly)) {
            LOG_ERROR(Frontend, "Failed to open cache file.");
            return generator();
        }

        if (!file1.resize(icon.size())) {
            LOG_ERROR(Frontend, "Failed to resize cache file to necessary size.");
            return generator();
        }

        if (file1.write(reinterpret_cast<const char*>(icon.data()), icon.size()) !=
            s64(icon.size())) {
            LOG_ERROR(Frontend, "Failed to write data to cache file.");
            return generator();
        }

        QFile file2{QString::fromStdString(path2)};
        if (file2.open(QFile::WriteOnly)) {
            file2.write(nacp.data(), nacp.size());
        }

        return std::make_pair(icon, nacp);
    }

    QFile file1(QString::fromStdString(path1));
    QFile file2(QString::fromStdString(path2));

    if (!file1.open(QFile::ReadOnly)) {
        LOG_ERROR(Frontend, "Failed to open cache file for reading.");
        return generator();
    }

    if (!file2.open(QFile::ReadOnly)) {
        LOG_ERROR(Frontend, "Failed to open cache file for reading.");
        return generator();
    }

    std::vector<u8> vec(file1.size());
    if (file1.read(reinterpret_cast<char*>(vec.data()), vec.size()) !=
        static_cast<s64>(vec.size())) {
        return generator();
    }

    const auto data = file2.readAll();
    return std::make_pair(vec, data.toStdString());
}

void GetMetadataFromControlNCA(const FileSys::PatchManager& patch_manager, const FileSys::NCA& nca,
                               std::vector<u8>& icon, std::string& name) {
    std::tie(icon, name) = GetGameListCachedObject(
        fmt::format("{:016X}", patch_manager.GetTitleID()), {}, [&patch_manager, &nca] {
            const auto [nacp, icon_f] = patch_manager.ParseControlNCA(nca);
            return std::make_pair(icon_f->ReadAllBytes(), nacp->GetApplicationName());
        });
}

bool HasSupportedFileExtension(const std::string& file_name) {
    const QFileInfo file = QFileInfo(QString::fromStdString(file_name));
    return QtCommon::supported_file_extensions.contains(file.suffix(), Qt::CaseInsensitive);
}

bool IsExtractedNCAMain(const std::string& file_name) {
    return QFileInfo(QString::fromStdString(file_name)).fileName() == QStringLiteral("main");
}

QString FormatGameName(const std::string& physical_name) {
    const QString physical_name_as_qstring = QString::fromStdString(physical_name);
    const QFileInfo file_info(physical_name_as_qstring);

    if (IsExtractedNCAMain(physical_name)) {
        return file_info.dir().path();
    }

    return physical_name_as_qstring;
}

// Loose ExeFS dumps (<game>/exefs/main, <game>/base/exefs/main, updates in
// <game>/updates/<title id>/exefs/main) have no control data, so they are named after their
// game folder.
QString LooseExeFSName(const std::string& physical_name) {
    QDir dir = QFileInfo(QString::fromStdString(physical_name)).dir();
    if (dir.dirName().compare(QStringLiteral("exefs"), Qt::CaseInsensitive) != 0 || !dir.cdUp()) {
        return {};
    }

    // Storage levels sit between the game folder and its content directories.
    const auto is_storage_level = [](const QString& name) {
        if (name.compare(QStringLiteral("base"), Qt::CaseInsensitive) == 0 ||
            name.compare(QStringLiteral("update"), Qt::CaseInsensitive) == 0 ||
            name.compare(QStringLiteral("updates"), Qt::CaseInsensitive) == 0) {
            return true;
        }
        return !name.isEmpty() &&
               std::all_of(name.cbegin(), name.cend(), [](QChar c) {
                   return c.isDigit() || (c >= QLatin1Char('a') && c <= QLatin1Char('f')) ||
                          (c >= QLatin1Char('A') && c <= QLatin1Char('F'));
               });
    };

    bool is_update = false;
    while (is_storage_level(dir.dirName())) {
        if (dir.dirName().compare(QStringLiteral("update"), Qt::CaseInsensitive) == 0 ||
            dir.dirName().compare(QStringLiteral("updates"), Qt::CaseInsensitive) == 0) {
            is_update = true;
        }
        if (!dir.cdUp()) {
            return {};
        }
    }

    const QString name = dir.dirName();
    if (name.isEmpty()) {
        return {};
    }
    if (is_update && !name.contains(QStringLiteral("update"), Qt::CaseInsensitive)) {
        return QObject::tr("%1 (update)").arg(name);
    }
    return name;
}

QString FormatPatchNameVersions(const FileSys::PatchManager& patch_manager,
                                Loader::AppLoader& loader, bool updatable = true) {
    QString out;
    FileSys::VirtualFile update_raw;
    loader.ReadUpdateRaw(update_raw);
    for (const auto& patch : patch_manager.GetPatches(update_raw, &loader)) {
        const bool is_update = patch.type == FileSys::PatchType::Update;
        if (!updatable && is_update) {
            continue;
        }

        const QString type =
            QString::fromStdString(patch.enabled ? patch.name : "[D] " + patch.name);

        if (patch.version.empty()) {
            out.append(QStringLiteral("%1\n").arg(type));
        } else {
            auto ver = patch.version;

            // Display container name for packed updates
            if (is_update && ver == "PACKED") {
                ver = Loader::GetFileTypeString(loader.GetFileType());
            }

            out.append(QStringLiteral("%1 (%2)\n").arg(type, QString::fromStdString(ver)));
        }
    }

    out.chop(1);
    return out;
}

std::vector<u8> ReadBundledGameIcon(u64 program_id) {
    if (program_id == 0) {
        return {};
    }

    QFile file{QStringLiteral(":/game_icons/%1.png")
                   .arg(QString::fromStdString(fmt::format("{:016X}", program_id)))};
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }

    const QByteArray bytes = file.readAll();
    return {bytes.begin(), bytes.end()};
}

// The expensive half of a row: container stays closed after this. The result is plain data,
// so it can be cached and the row rebuilt without touching the file again.
GameListParseCache::EntryData MakeEntryData(const std::string& path, const std::string& name,
                                            const std::size_t size, const std::vector<u8>& icon,
                                            Loader::AppLoader& loader, u64 program_id,
                                            const FileSys::PatchManager& patch) {
    auto const file_type = loader.GetFileType();
    auto const file_type_string = Loader::GetFileTypeString(file_type);

    QString patch_versions = GetGameListCachedObject(
        fmt::format("{:016X}", patch.GetTitleID()), "pv.txt", [&patch, &loader] {
            return FormatPatchNameVersions(patch, loader, loader.IsRomFSUpdatable());
        });

    FileSys::NACP nacp{};
    // An NX tree snapshot is already the updated game. A NUP with a base lists its optional
    // update through GetPatches; an update-only NUP is itself the bootable program version.
    const bool nup_update_only =
        file_type == Loader::FileType::NUP &&
        static_cast<const Loader::AppLoader_NUP&>(loader).IsUpdateOnly();
    if (((file_type == Loader::FileType::NX && !loader.IsRomFSUpdatable()) || nup_update_only) &&
        loader.ReadControlData(nacp) == Loader::ResultStatus::Success) {
        const std::string version_string = nacp.GetVersionString();
        if (!version_string.empty()) {
            if (!patch_versions.isEmpty()) {
                patch_versions += QLatin1Char('\n');
            }
            patch_versions += QStringLiteral("Update (%1)").arg(
                QString::fromStdString(version_string));
        }
    }

    const QString game_version = QString::fromStdString(
        GameListVersion::Resolve(patch_versions.toStdString(), patch, loader));

    // Satsuma's icon handling replaces existing Control NCA / pre-3.7 icons automatically:
    // bundled icon -> post-3.7 user artwork -> Satsuma boxart (built-in or cached pack) ->
    // background boxart prefetch (showing Control NCA `icon` only as temporary fallback).
    std::vector<u8> picture = ReadBundledGameIcon(program_id);
    std::string cover_slug;
    if (picture.empty() && program_id != 0) {
        picture = Common::ArtworkCache::ReadCachedArtwork(program_id);
    }
    if (picture.empty() && program_id != 0) {
        cover_slug = QtCommon::Boxart::GetSlug(program_id, name);
        picture = QtCommon::Boxart::FindCover(program_id, cover_slug);
        if (picture.empty() && !cover_slug.empty()) {
            QtCommon::Boxart::Prefetch(program_id, cover_slug);
        } else {
            cover_slug.clear();
        }
    }
    if (picture.empty()) {
        picture = icon;
    }

    GameListParseCache::EntryData data;
    data.path = path;
    data.name = name;
    data.icon = std::move(picture);
    data.file_type_string = file_type_string;
    data.program_id = program_id;
    data.size = size;
    data.patch_versions = patch_versions.toStdString();
    data.game_version = game_version.toStdString();
    data.cover_slug = std::move(cover_slug);
    data.loose_dump = IsExtractedNCAMain(path);
    return data;
}

QList<QStandardItem*> MakeGameListEntry(const std::string& path, const std::string& name,
                                        const std::size_t size, const std::vector<u8>& icon,
                                        Loader::AppLoader& loader, u64 program_id,
                                        const PlayTime::PlayTimeManager& play_time_manager,
                                        const FileSys::PatchManager& patch) {
    const auto data = MakeEntryData(path, name, size, icon, loader, program_id, patch);
    return GameListWorker::BuildRow(data, play_time_manager.GetPlayTime(program_id));
}

// A file's identity for the parse cache: the discovery path is canonical by construction
// (it is always built by walking the configured game directories), and size + mtime catch
// every edit that matters to the row.
struct FileFingerprint {
    bool valid = false;
    u64 size = 0;
    s64 mtime_ns = 0;
};

FileFingerprint FingerprintFile(const std::filesystem::path& path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) {
        return {};
    }
    const auto mtime = std::filesystem::last_write_time(path, ec);
    if (ec) {
        return {};
    }
    return {true, size,
            std::chrono::duration_cast<std::chrono::nanoseconds>(mtime.time_since_epoch()).count()};
}
} // Anonymous namespace

GameListWorker::GameListWorker(FileSys::VirtualFilesystem vfs_,
                               FileSys::ManualContentProvider* provider_,
                               QVector<UISettings::GameDir>& game_dirs_,
                               const PlayTime::PlayTimeManager& play_time_manager_,
                               Core::System& system_, GameListRefreshReason reason_)
    : vfs{std::move(vfs_)}, provider{provider_}, game_dirs{game_dirs_},
      play_time_manager{play_time_manager_}, system{system_}, reason{reason_} {
    // We want the game list to manage our lifetime.
    setAutoDelete(false);
}

QList<QStandardItem*> GameListWorker::BuildRow(const GameListParseCache::EntryData& data,
                                               u64 play_time) {
    // A cached row can predate the cover it waits for, and its download already happened this
    // session, so look in the pack again; only a row still without Satsuma cover keeps the slug.
    std::vector<u8> icon = data.icon;
    QString cover_slug = QString::fromStdString(data.cover_slug);
    if (auto bundled_icon = ReadBundledGameIcon(data.program_id); !bundled_icon.empty()) {
        icon = std::move(bundled_icon);
        cover_slug.clear();
    } else if (data.program_id != 0) {
        if (auto cached_artwork = Common::ArtworkCache::ReadCachedArtwork(data.program_id);
            !cached_artwork.empty()) {
            icon = std::move(cached_artwork);
            cover_slug.clear();
        } else if (!cover_slug.isEmpty()) {
            if (auto cover = QtCommon::Boxart::FindCover(data.program_id, data.cover_slug);
                !cover.empty()) {
                icon = std::move(cover);
                cover_slug.clear();
            } else {
                QtCommon::Boxart::Prefetch(data.program_id, data.cover_slug);
            }
        }
    }
    auto* const name_item = new GameListItemPath(
        FormatGameName(data.path), icon, QString::fromStdString(data.name),
        QString::fromStdString(data.file_type_string), data.program_id, play_time,
        QString::fromStdString(data.patch_versions), QString::fromStdString(data.game_version));
    if (!cover_slug.isEmpty()) {
        name_item->setData(cover_slug, GameListItemPath::CoverSlugRole);
    }
    QList<QStandardItem*> entry{
        name_item,
        new GameListItemCompat(data.program_id),
        new GameListItem(QString::fromStdString(data.file_type_string)),
        new GameListItemSize(data.size),
        new GameListItemPlayTime(play_time),
        new GameListItem(QString::fromStdString(data.patch_versions)),
    };
    if (data.loose_dump) {
        entry[GameListModel::COLUMN_SIZE]->setText(tr("Not scanned"));
        entry[GameListModel::COLUMN_SIZE]->setToolTip(
            tr("Folder size is not calculated during game discovery."));
    }
    return entry;
}

GameListWorker::~GameListWorker() {
    this->disconnect();
    Stop();
}

void GameListWorker::Stop() {
    if (!stop_requested.exchange(true)) {
        processing_completed.Wait();
    }
}

void GameListWorker::ProcessEvents(GameListModel* model) {
    // An event may spin a nested event loop that replaces this worker, in which case stop.
    while (model->current_worker.get() == this) {
        std::function<void(GameListModel*)> func;
        {
            // Lock queue to protect concurrent modification.
            std::scoped_lock lk(lock);

            // If we can't pop a function, return.
            if (queued_events.empty()) {
                return;
            }

            // Pop a function.
            func = std::move(queued_events.back());
            queued_events.pop_back();
        }

        // Run the function.
        func(model);
    }
}

template <typename F>
void GameListWorker::RecordEvent(F&& func) {
    {
        // Lock queue to protect concurrent modification.
        std::scoped_lock lk(lock);

        // Add the function into the front of the queue.
        queued_events.emplace_front(std::move(func));
    }

    // Data now available.
    emit DataAvailable();
}

void GameListWorker::AddTitlesToGameList(GameListDir* parent_dir, GameListItemType parent_type) {
    using namespace FileSys;

    const auto& cache = system.GetContentProviderUnion();

    auto installed_games = cache.ListEntriesFilterOrigin(std::nullopt, TitleType::Application,
                                                         ContentRecordType::Program);

    if (parent_type == GameListItemType::SdmcDir) {
        installed_games = cache.ListEntriesFilterOrigin(
            ContentProviderUnionSlot::SDMC, TitleType::Application, ContentRecordType::Program);
    } else if (parent_type == GameListItemType::UserNandDir) {
        installed_games = cache.ListEntriesFilterOrigin(
            ContentProviderUnionSlot::UserNAND, TitleType::Application, ContentRecordType::Program);
    } else if (parent_type == GameListItemType::SysNandDir) {
        installed_games = cache.ListEntriesFilterOrigin(
            ContentProviderUnionSlot::SysNAND, TitleType::Application, ContentRecordType::Program);
    }

    for (const auto& [slot, game] : installed_games) {
        if (slot == ContentProviderUnionSlot::FrontendManual) {
            continue;
        }

        const auto file = cache.GetEntryUnparsed(game.title_id, game.type);
        std::unique_ptr<Loader::AppLoader> loader = Loader::GetLoader(system, file);
        if (!loader) {
            continue;
        }

        std::vector<u8> icon;
        std::string name;
        u64 program_id = 0;
        const auto result = loader->ReadProgramId(program_id);

        if (result != Loader::ResultStatus::Success) {
            continue;
        }

        const PatchManager patch{program_id, system.GetFileSystemController(),
                                 system.GetContentProvider()};
        LOG_INFO(Frontend, "PatchManager initiated for id {:X}", program_id);
        const auto control = cache.GetEntry(game.title_id, ContentRecordType::Control);
        if (control != nullptr) {
            GetMetadataFromControlNCA(patch, *control, icon, name);
        }
        if (program_id != 0) {
            if (auto bundled_icon = ReadBundledGameIcon(program_id); !bundled_icon.empty()) {
                icon = std::move(bundled_icon);
            } else if (auto cached_icon = Common::ArtworkCache::ReadCachedArtwork(program_id);
                       !cached_icon.empty()) {
                icon = std::move(cached_icon);
            }
            if (name.empty() || name == " ") {
                if (auto sidecar_title = Common::ArtworkCache::ReadSidecarTitle(program_id);
                    !sidecar_title.empty()) {
                    name = std::move(sidecar_title);
                }
            }
        }

        auto entry = MakeGameListEntry(file->GetFullPath(), name, file->GetSize(), icon, *loader,
                                       program_id, play_time_manager, patch);
        auto pending = std::make_shared<PendingRow>(std::move(entry));
        RecordEvent([=](GameListModel* model) { model->AddEntry(pending->Release(), parent_dir); });
        ++parsed_entries;
    }
}

void GameListWorker::ScanFileSystem(ScanTarget target, const std::vector<std::filesystem::path>& files,
                                    GameListDir* parent_dir,
                                    FileSys::ManualContentProvider* target_provider) {
    FileSys::ManualContentProvider* const content_provider =
        target_provider != nullptr ? target_provider : provider;
    const auto process_candidate = [this, target, parent_dir,
                                    content_provider](const std::filesystem::path& path) {
        const auto physical_name = Common::FS::PathToUTF8String(path);

        // The incremental refresh, list pass: a file whose path, size and modification time
        // match the last scan reuses its parsed row, so only new or modified files pay the
        // container parse at all. Play time is looked up now, not cached: it changes while
        // the file does not. (The provider pass below never takes this branch.)
        FileFingerprint fingerprint{};
        if (target == ScanTarget::PopulateGameList) {
            fingerprint = FingerprintFile(path);
            if (fingerprint.valid) {
                const auto* cached = GameListParseCache::Global().Find(
                    physical_name, fingerprint.size, fingerprint.mtime_ns);
                if (cached != nullptr) {
                    auto pending = std::make_shared<PendingRow>(
                        BuildRow(*cached, play_time_manager.GetPlayTime(cached->program_id)));
                    RecordEvent([=](GameListModel* model) {
                        model->AddEntry(pending->Release(), parent_dir);
                    });
                    // Remember it for the next scan: see ReportMissingGames.
                    std::scoped_lock event_lock(lock);
                    listed_this_scan.insert(physical_name);
                    ++reused_entries;
                    return;
                }
            }
        }

        const auto file = vfs->OpenFile(physical_name, FileSys::OpenMode::Read);
        if (!file) {
            return;
        }

        auto loader = Loader::GetLoader(system, file);
        if (!loader) {
            return;
        }

        const auto file_type = loader->GetFileType();
        if (file_type == Loader::FileType::Unknown || file_type == Loader::FileType::Error) {
            return;
        }

        if (target == ScanTarget::PopulateGameList &&
            (file_type == Loader::FileType::XCI || file_type == Loader::FileType::XCZ ||
             file_type == Loader::FileType::NSP || file_type == Loader::FileType::NSZ ||
             file_type == Loader::FileType::NUP || file_type == Loader::FileType::NX) &&
            !Loader::IsBootableGameContainer(file, file_type)) {
            // Update- and DLC-only containers stay hidden. One whose programs cannot be
            // decrypted is listed so the player sees that keys are missing.
            const auto status = Loader::GetContainerProgramStatus(file, file_type);
            const auto reason = Loader::GetResultStatusString(status);
            if (!Loader::IsMissingKeyStatus(status)) {
                if (status != Loader::ResultStatus::Success &&
                    status != Loader::ResultStatus::ErrorNSPMissingProgramNCA &&
                    status != Loader::ResultStatus::ErrorMissingBKTRBaseRomFS) {
                    LOG_WARNING(Frontend, "Not listing {}: {}", physical_name, reason);
                }
                return;
            }
            LOG_WARNING(Frontend, "Listing {} without its content: {}", physical_name, reason);

            const auto file_type_string =
                QString::fromStdString(Loader::GetFileTypeString(file_type));
            auto* const path_item = new GameListItemPath(
                FormatGameName(physical_name), {},
                QFileInfo(QString::fromStdString(physical_name)).completeBaseName(),
                file_type_string, 0, 0, {});
            path_item->setData(tr("%1\nDump current keys from your own console and install them "
                                  "with Tools > Install Decryption Keys.")
                                   .arg(QString::fromStdString(reason)),
                               Qt::ToolTipRole);
            auto pending = std::make_shared<PendingRow>(QList<QStandardItem*>{
                path_item,
                new GameListItem(file_type_string),
                new GameListItemSize(Common::FS::GetSize(physical_name)),
                new GameListItemPlayTime(0),
                new GameListItem(tr("Decryption keys missing")),
            });
            RecordEvent([=](GameListModel* model) {
                model->AddEntry(pending->Release(), parent_dir);
            });
            ++parsed_entries;
            return;
        }

        u64 program_id = 0;
        const auto res2 = loader->ReadProgramId(program_id);

        if (target == ScanTarget::FillManualContentProvider) {
            if (res2 == Loader::ResultStatus::Success && file_type == Loader::FileType::NCA) {
                content_provider->AddEntry(
                    FileSys::TitleType::Application,
                    FileSys::GetCRTypeFromNCAType(FileSys::NCA{file}.GetType()), program_id, file);
            } else if (file_type == Loader::FileType::NX) {
                // An archive brings its own updates and add-ons, whatever the setting.
                std::vector<u64> nx_program_ids;
                if (loader->ReadProgramIds(nx_program_ids) == Loader::ResultStatus::Success &&
                    nx_program_ids.size() > 1) {
                    for (const u64 nx_id : nx_program_ids) {
                        Loader::AppLoader_NX app_loader{system, file, nx_id};
                        app_loader.RegisterContent(*content_provider, true);
                    }
                } else {
                    static_cast<Loader::AppLoader_NX&>(*loader).RegisterContent(*content_provider,
                                                                                true);
                }
            } else if (file_type == Loader::FileType::NUP) {
                // Register bootable .nup titles (Switch 1 & Switch 2) and their carried add-ons so
                // HOME Menu discovers them alongside native archives regardless of settings.
                void(content_provider->AddEntriesFromContainer(file));
            } else if (Settings::values.ext_content_from_game_dirs.GetValue() &&
                       (file_type == Loader::FileType::XCI ||
                        file_type == Loader::FileType::XCZ ||
                        file_type == Loader::FileType::NSP ||
                        file_type == Loader::FileType::NSZ)) {
                void(content_provider->AddEntriesFromContainer(file));
            }
        } else {
            std::vector<u64> program_ids;
            loader->ReadProgramIds(program_ids);

            const auto addEntry = [this, physical_name, parent_dir,
                                   fingerprint](std::unique_ptr<Loader::AppLoader>& app_loader,
                                                const u64 id) {
                std::vector<u8> icon = ReadBundledGameIcon(id);
                if (icon.empty() && id != 0) {
                    icon = Common::ArtworkCache::ReadCachedArtwork(id);
                }
                if (icon.empty()) {
                    [[maybe_unused]] const auto res1 = app_loader->ReadIcon(icon);
                }

                std::string name = " ";
                const auto res3 = app_loader->ReadTitle(name);
                if ((res3 != Loader::ResultStatus::Success || name.empty() || name == " ") &&
                    id != 0) {
                    if (auto sidecar_title = Common::ArtworkCache::ReadSidecarTitle(id);
                        !sidecar_title.empty()) {
                        name = std::move(sidecar_title);
                    }
                }
                if ((res3 != Loader::ResultStatus::Success || name.empty() || name == " ") &&
                    IsExtractedNCAMain(physical_name)) {
                    if (const QString loose = LooseExeFSName(physical_name); !loose.isEmpty()) {
                        name = loose.toStdString();
                    }
                }
                if ((res3 != Loader::ResultStatus::Success || name.empty() || name == " ") &&
                    (app_loader->GetFileType() == Loader::FileType::NX ||
                     app_loader->GetFileType() == Loader::FileType::NUP)) {
                    // A dump without control data has no title: show the file name.
                    name = QFileInfo(QString::fromStdString(physical_name))
                               .completeBaseName()
                               .toStdString();
                }

                const FileSys::PatchManager patch{id, system.GetFileSystemController(),
                                                  system.GetContentProvider()};

                const bool loose_dump = IsExtractedNCAMain(physical_name);
                const u64 size = loose_dump ? 0 : Common::FS::GetSize(physical_name);

                auto data = MakeEntryData(physical_name, name, size, icon, *app_loader, id, patch);
                if (fingerprint.valid) {
                    GameListParseCache::Global().Store(data, fingerprint.size,
                                                       fingerprint.mtime_ns);
                }
                auto pending =
                    std::make_shared<PendingRow>(BuildRow(data, play_time_manager.GetPlayTime(id)));
                RecordEvent([=](GameListModel* model) {
                    model->AddEntry(pending->Release(), parent_dir);
                });
                // Remember it for the next scan: see ReportMissingGames.
                std::scoped_lock event_lock(lock);
                listed_this_scan.insert(physical_name);
                ++parsed_entries;
            };

            if (res2 == Loader::ResultStatus::Success && program_ids.size() > 1 &&
                (file_type == Loader::FileType::XCI || file_type == Loader::FileType::XCZ ||
                 file_type == Loader::FileType::NSP || file_type == Loader::FileType::NSZ)) {
                for (const auto id : program_ids) {
                    // dravee suggested this, only viable way to
                    // not show sub-games in qlaunch for now.
                    if ((id & 0xFFF) != 0) {
                        continue;
                    }
                    loader = Loader::GetLoader(system, file, id);
                    if (!loader) {
                        continue;
                    }

                    addEntry(loader, id);
                }
            } else {
                addEntry(loader, program_id);
            }
        }
    };

    for (const auto& path : files) {
        if (stop_requested) {
            break;
        }
        // Loose executables cannot contribute NCA content to the manual provider.
        if (target == ScanTarget::FillManualContentProvider &&
            IsExtractedNCAMain(Common::FS::PathToUTF8String(path))) {
            continue;
        }
        process_candidate(path);
    }
}

void GameListWorker::run() {
    const auto started = std::chrono::steady_clock::now();
    watch_list.clear();
    reused_entries = 0;
    parsed_entries = 0;
    FileSys::ManualContentProvider temp_provider;

    const auto DirEntryReady = [&](GameListDir* game_list_dir) {
        auto pending = std::make_shared<std::unique_ptr<GameListDir>>(game_list_dir);
        RecordEvent([=](GameListModel* model) { model->AddDirEntry(pending->release()); });
    };

    struct PendingDirScan {
        GameListDir* game_list_dir{};
        GameListItemType parent_type{};
        bool is_scan{};
        std::vector<std::filesystem::path> files;
    };
    std::vector<PendingDirScan> pending_dirs;

    GameListDir* first_scanned_dir = nullptr;
    for (UISettings::GameDir& game_dir : game_dirs) {
        if (stop_requested) {
            break;
        }

        GameListDir* game_list_dir;
        bool scan = false;

        if (game_dir.path == std::string("SDMC")) {
            game_list_dir = new GameListDir(game_dir, GameListItemType::SdmcDir);
        } else if (game_dir.path == std::string("UserNAND")) {
            game_list_dir = new GameListDir(game_dir, GameListItemType::UserNandDir);
        } else if (game_dir.path == std::string("SysNAND")) {
            game_list_dir = new GameListDir(game_dir, GameListItemType::SysNandDir);
        } else {
            const QString qpath = QString::fromStdString(game_dir.path);
            if (QDir(qpath).exists()) {
                watch_list.append(qpath);
            }

            game_list_dir = new GameListDir(game_dir);
            scan = true;
        }

        const auto parent_type = static_cast<GameListItemType>(game_list_dir->type());
        DirEntryReady(game_list_dir);
        if (scan) {
            auto discovery = GameListDiscovery::Discover(
                std::filesystem::path(Common::FS::ToU8String(game_dir.path)), game_dir.deep_scan,
                [](const auto& path) {
                    const auto name = Common::FS::PathToUTF8String(path);
                    return HasSupportedFileExtension(name) || IsExtractedNCAMain(name);
                },
                [this] { return stop_requested.load(); });
            for (const auto& directory : discovery.directories) {
                watch_list.append(QString::fromStdString(Common::FS::PathToUTF8String(directory)));
            }
            LOG_INFO(Frontend,
                     "Discovery: candidates={} directories={} skipped_romfs={} errors={} cancelled={}",
                     discovery.files.size(), discovery.directories.size(), discovery.skipped_romfs,
                     discovery.errors, stop_requested.load());
            ScanFileSystem(ScanTarget::FillManualContentProvider, discovery.files, game_list_dir,
                           &temp_provider);
            if (first_scanned_dir == nullptr) {
                first_scanned_dir = game_list_dir;
            }
            pending_dirs.push_back(
                {game_list_dir, parent_type, true, std::move(discovery.files)});
        } else {
            pending_dirs.push_back({game_list_dir, parent_type, false, {}});
        }
    }

    if (!stop_requested) {
        provider->SwapEntries(temp_provider);
        for (const auto& pending : pending_dirs) {
            if (stop_requested) {
                break;
            }
            if (pending.is_scan) {
                ScanFileSystem(ScanTarget::PopulateGameList, pending.files, pending.game_list_dir,
                               provider);
            } else {
                AddTitlesToGameList(pending.game_list_dir, pending.parent_type);
            }
        }
    }

    // Every directory is scanned: report the games that are no longer there (see the function).
    // They are listed under the first scanned directory, the one a moved file came from.
    ReportMissingGames(first_scanned_dir);

    watch_list.removeDuplicates();
    const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - started)
                                .count();
    LOG_INFO(Frontend, "Game discovery finished: elapsed_ms={} watched={} cancelled={}", elapsed_ms,
             watch_list.size(), stop_requested.load());
    LOG_INFO(Frontend, "library refresh: {} entries, {} reused, {} parsed, {} ms (reason: {})",
             reused_entries + parsed_entries, reused_entries, parsed_entries, elapsed_ms,
             ToString(reason));
    RecordEvent([this](GameListModel* model) { model->DonePopulating(watch_list); });
    processing_completed.Set();
}

void GameListWorker::ReportMissingGames(GameListDir* parent_dir) {
    if (stop_requested.load()) {
        return;
    }

    // A path listed last scan that is not on disk any more was moved or deleted. Nothing else in
    // the UI ever says so: the row the player was using is just gone, which is how "I deleted my
    // MKW .nup and the game vanished" is read. Show the file so it is clear what happened and
    // where it was. The record below is then rewritten from this scan, so the row appears once.
    //
    // Only files under a directory still being scanned can be "gone": a folder the player removed
    // from the game list takes its whole contents with it, which is not a game going missing.
    QStringList scan_roots;
    for (const UISettings::GameDir& game_dir : std::as_const(game_dirs)) {
        if (game_dir.path != "SDMC" && game_dir.path != "UserNAND" && game_dir.path != "SysNAND") {
            scan_roots.append(QDir::fromNativeSeparators(QString::fromStdString(game_dir.path)));
        }
    }
    // Windows paths are case-insensitive, and the stored directory and the discovered file can
    // differ in case (the folder picker keeps what the player typed).
    constexpr Qt::CaseSensitivity path_case =
#ifdef _WIN32
        Qt::CaseInsensitive;
#else
        Qt::CaseSensitive;
#endif
    const auto under_a_scan_root = [&scan_roots](const QString& path) {
        return std::ranges::any_of(scan_roots, [&path](const QString& root) {
            const QString prefix =
                root.endsWith(QLatin1Char('/')) ? root : root + QLatin1Char('/');
            return path.startsWith(prefix, path_case);
        });
    };

    QStringList missing;
    for (const QString& previous : std::as_const(UISettings::values.listed_games)) {
        if (previous.isEmpty()) {
            continue;
        }
        const QString path = QDir::fromNativeSeparators(previous);
        if (!QFileInfo::exists(path) && under_a_scan_root(path)) {
            missing.append(previous);
        }
    }

    // A non-flat list attaches rows to the directory they came from; with none scanned there is
    // nowhere to put them, so only the record for the next scan is written.
    if (!missing.isEmpty() && parent_dir == nullptr) {
        LOG_WARNING(Frontend,
                    "{} game file(s) moved or were deleted, but no scanned directory is open to "
                    "list them under",
                    missing.size());
        missing.clear();
    }
    // PendingRow owns the items until the model takes them, so a scan cancelled in between
    // deletes rather than leaks them.
    auto rows = std::make_shared<std::deque<std::shared_ptr<PendingRow>>>();
    for (const QString& path : std::as_const(missing)) {
        const QString name = QFileInfo(path).completeBaseName();
        LOG_WARNING(Frontend, "Game no longer found: {}", path.toStdString());
        auto* const path_item =
            new GameListItemPath(QDir::toNativeSeparators(path), {}, name, {}, 0, 0, {});
        path_item->setData(true, GameListItemPath::MissingRole);
        path_item->setData(tr("This game's file is no longer where it was, so it is not in the "
                              "list any more.\n\n%1\n\nIf it was deleted by accident, put the "
                              "file back: its saves are kept in the NAND save data, not in the "
                              "game file.")
                               .arg(QDir::toNativeSeparators(path)),
                           Qt::ToolTipRole);
        rows->push_back(std::make_shared<PendingRow>(QList<QStandardItem*>{
            path_item,
            new GameListItem(tr("Missing")),
            new GameListItemSize(0),
            new GameListItemPlayTime(0),
            new GameListItem(tr("File not found")),
        }));
    }

    RecordEvent([rows, parent_dir](GameListModel* model) {
        for (auto& row : *rows) {
            model->AddEntry(row->Release(), parent_dir);
        }
    });

    // This scan's list becomes the one the next scan compares against. The rows just made for
    // missing files are not in it: they go away with the next scan unless the file comes back.
    // Written here rather than in the event above, because a refresh replaces the worker and
    // ProcessEvents then drops its queued events: the record would go stale and the same files
    // would be reported missing on every scan. Scanning runs one worker at a time, so this is the
    // only writer.
    UISettings::values.listed_games.clear();
    std::scoped_lock event_lock(lock);
    for (const auto& path : listed_this_scan) {
        UISettings::values.listed_games.append(QString::fromStdString(path));
    }
}
