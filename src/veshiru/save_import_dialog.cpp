// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Lichii Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "veshiru/save_import_dialog.h"

#include <algorithm>
#include <chrono>

#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <fmt/format.h>

#include "common/fs/path_util.h"
#include "common/settings.h"
#include "core/core.h"
#include "core/hle/service/acc/profile_manager.h"
#include "frontend_common/data_manager.h"
#include "qt_common/qt_common.h"

namespace fs = std::filesystem;

namespace {

QString PathToQString(const fs::path& path) {
#ifdef _WIN32
    return QString::fromStdWString(path.wstring());
#else
    return QString::fromStdString(path.string());
#endif
}

fs::path QStringToPath(const QString& text) {
#ifdef _WIN32
    return fs::path{text.toStdWString()};
#else
    return fs::path{text.toStdString()};
#endif
}

QString FormatModified(fs::file_time_type time) {
    const auto sys_now = std::chrono::system_clock::now();
    const auto file_now = fs::file_time_type::clock::now();
    const auto sys_time =
        std::chrono::time_point_cast<std::chrono::system_clock::duration>(time - file_now + sys_now);
    const auto seconds =
        std::chrono::duration_cast<std::chrono::seconds>(sys_time.time_since_epoch()).count();
    return QLocale().toString(QDateTime::fromSecsSinceEpoch(seconds).toLocalTime(),
                              QLocale::ShortFormat);
}

QString FormatProfile(const Common::FS::SaveImport::FoundSave& save) {
    if (!save.profile.empty()) {
        return QString::fromStdString(save.profile);
    }
    if (save.user_id.size() > 8) {
        return QString::fromStdString(save.user_id.substr(0, 8) + "...");
    }
    return QString::fromStdString(save.user_id);
}

} // namespace

SaveImportDialog::SaveImportDialog(u64 title_id_, QWidget* parent)
    : QDialog(parent), title_id(title_id_) {
    setWindowTitle(tr("Import Save Data"));
    resize(700, 420);

    auto* layout = new QVBoxLayout(this);

    auto* description = new QLabel(
        tr("Select save data for title %1 to copy into Veshiru. Saves from Veshiru (including "
           "other profile folders and save backups), Eglantine, Satsuma, Eden, Lichii, Nemyu, "
           "yuzu, suyu, sudachi, citron, torzu, and Ryujinx are listed below, or use Browse "
           "Folder to pick a portable install or save folder.")
            .arg(QString::fromStdString(fmt::format("{:016X}", title_id))),
        this);
    description->setWordWrap(true);
    layout->addWidget(description);

    list = new QTreeWidget(this);
    list->setColumnCount(4);
    list->setHeaderLabels({tr("Emulator"), tr("Profile"), tr("Modified"), tr("Size")});
    list->setRootIsDecorated(false);
    list->setAlternatingRowColors(true);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setSelectionBehavior(QAbstractItemView::SelectRows);
    list->header()->setStretchLastSection(false);
    list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    list->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    layout->addWidget(list, 1);

    auto* source_row = new QHBoxLayout();
    auto* browse = new QPushButton(tr("Browse Folder..."), this);
    delete_backup_button = new QPushButton(tr("Delete Selected Backup"), this);
    delete_backup_button->setEnabled(false);
    source_row->addWidget(browse);
    source_row->addWidget(delete_backup_button);
    source_row->addStretch();
    layout->addLayout(source_row);

    auto* profile_row = new QHBoxLayout();
    profile_row->addWidget(new QLabel(tr("Import into Veshiru profile:"), this));
    profile_box = new QComboBox(this);
    PopulateProfileBox();
    profile_row->addWidget(profile_box, 1);
    layout->addLayout(profile_row);

    auto* notice = new QLabel(
        tr("Any existing Veshiru save for that profile will be backed up in the save folder "
           "before copying."),
        this);
    notice->setWordWrap(true);
    layout->addWidget(notice);

    auto* buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, this);
    import_button = buttons->button(QDialogButtonBox::Ok);
    import_button->setText(tr("Import"));
    import_button->setEnabled(false);
    layout->addWidget(buttons);

    connect(browse, &QPushButton::clicked, this, &SaveImportDialog::OnBrowse);
    connect(delete_backup_button, &QPushButton::clicked, this,
            &SaveImportDialog::OnDeleteSelectedBackup);
    connect(list, &QTreeWidget::itemSelectionChanged, this,
            &SaveImportDialog::UpdateSelectionButtons);
    connect(list, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem*, int) { OnImport(); });
    connect(buttons, &QDialogButtonBox::accepted, this, &SaveImportDialog::OnImport);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    RefreshSaveList();
}

void SaveImportDialog::PopulateProfileBox() {
    const auto& profiles = QtCommon::system->GetProfileManager();
    const auto current_index = static_cast<std::size_t>(Settings::values.current_user.GetValue());
    int selected = 0;
    for (std::size_t index = 0; index < profiles.GetUserCount(); ++index) {
        const auto uuid = profiles.GetUser(index);
        if (!uuid || !uuid->IsValid()) {
            continue;
        }
        Service::Account::ProfileBase base{};
        if (!profiles.GetProfileBase(*uuid, base)) {
            continue;
        }
        const auto* raw_name = reinterpret_cast<const char*>(base.username.data());
        const auto end = std::find(raw_name, raw_name + base.username.size(), '\0');
        std::string name{raw_name, end};
        const auto folder = Common::FS::SaveImport::UserFolderName(uuid->uuid);
        const auto label = name.empty()
                               ? QString::fromStdString(folder)
                               : QStringLiteral("%1 (%2)").arg(
                                     QString::fromStdString(name),
                                     QString::fromStdString(folder.substr(0, 8)));
        if (index == current_index) {
            selected = profile_box->count();
        }
        profile_box->addItem(label, QString::fromStdString(folder));
    }
    if (profile_box->count() > 0) {
        profile_box->setCurrentIndex(selected);
    }
}

void SaveImportDialog::RefreshSaveList() {
    list->clear();
    saves.clear();
    AppendSaves(Common::FS::SaveImport::FindKnownSaves(title_id));
    UpdateSelectionButtons();
}

void SaveImportDialog::AppendSaves(std::vector<Common::FS::SaveImport::FoundSave> found) {
    for (auto& save : found) {
        const bool already_listed =
            std::ranges::any_of(saves, [&](const Common::FS::SaveImport::FoundSave& existing) {
                std::error_code ec;
                return fs::equivalent(existing.path, save.path, ec) && !ec;
            });
        if (already_listed) {
            continue;
        }
        const int row = static_cast<int>(saves.size());
        auto* item = new QTreeWidgetItem(list);
        item->setText(0, QString::fromStdString(save.emulator));
        item->setText(1, FormatProfile(save));
        item->setText(2, FormatModified(save.modified));
        item->setText(
            3, QString::fromStdString(FrontendCommon::DataManager::ReadableBytesSize(save.size)));
        item->setToolTip(0, PathToQString(save.path));
        item->setToolTip(1, PathToQString(save.path));
        item->setData(0, Qt::UserRole, row);
        saves.push_back(std::move(save));
    }
    if (list->currentItem() == nullptr && list->topLevelItemCount() > 0) {
        list->setCurrentItem(list->topLevelItem(0));
    }
}

void SaveImportDialog::UpdateSelectionButtons() {
    auto* item = list->currentItem();
    if (!item || profile_box->count() == 0) {
        import_button->setEnabled(false);
        delete_backup_button->setEnabled(false);
        return;
    }
    const int row = item->data(0, Qt::UserRole).toInt();
    if (row < 0 || static_cast<std::size_t>(row) >= saves.size()) {
        import_button->setEnabled(false);
        delete_backup_button->setEnabled(false);
        return;
    }
    import_button->setEnabled(true);
    delete_backup_button->setEnabled(Common::FS::SaveImport::IsSaveBackupPath(saves[row].path));
}

void SaveImportDialog::OnBrowse() {
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Select Emulator Data or Save Folder"), QString{});
    if (dir.isEmpty()) {
        return;
    }
    auto found = Common::FS::SaveImport::FindSaves(QStringToPath(dir), "Folder", title_id);
    if (found.empty()) {
        QMessageBox::information(
            this, tr("No Save Data Found"),
            tr("No save data for title %1 was found in that folder.")
                .arg(QString::fromStdString(fmt::format("{:016X}", title_id))));
        return;
    }
    const int first_new_row = list->topLevelItemCount();
    AppendSaves(std::move(found));
    if (first_new_row < list->topLevelItemCount()) {
        list->setCurrentItem(list->topLevelItem(first_new_row));
    }
}

void SaveImportDialog::OnDeleteSelectedBackup() {
    auto* item = list->currentItem();
    if (!item) {
        return;
    }
    const int row = item->data(0, Qt::UserRole).toInt();
    if (row < 0 || static_cast<std::size_t>(row) >= saves.size()) {
        return;
    }
    const auto& save = saves[static_cast<std::size_t>(row)];
    if (!Common::FS::SaveImport::IsSaveBackupPath(save.path)) {
        return;
    }
    const auto answer = QMessageBox::question(
        this, tr("Delete Save Backup"),
        tr("Delete save backup \"%1\" (%2)?\n\n%3")
            .arg(FormatProfile(save),
                 QString::fromStdString(FrontendCommon::DataManager::ReadableBytesSize(save.size)),
                 PathToQString(save.path)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    if (!Common::FS::SaveImport::DeleteSaveBackup(save.path)) {
        QMessageBox::warning(this, tr("Delete Failed"),
                             tr("Could not delete the selected save backup."));
        return;
    }
    RefreshSaveList();
}

fs::path SaveImportDialog::DestinationPath(bool device) const {
    const std::string user_folder =
        device ? std::string{"0000000000000000"} : profile_box->currentData().toString().toStdString();
    return Common::FS::GetEdenPath(Common::FS::EdenPath::SaveDir) / "user" / "save" /
           "0000000000000000" / user_folder / fmt::format("{:016X}", title_id);
}

void SaveImportDialog::OnImport() {
    auto* item = list->currentItem();
    if (!item || profile_box->count() == 0) {
        return;
    }
    const int row = item->data(0, Qt::UserRole).toInt();
    if (row < 0 || static_cast<std::size_t>(row) >= saves.size()) {
        return;
    }
    const auto& save = saves[static_cast<std::size_t>(row)];
    const auto destination = DestinationPath(save.device);
    std::error_code ec;
    if (fs::exists(destination, ec) && fs::equivalent(save.path, destination, ec) && !ec) {
        QMessageBox::information(this, tr("Save Already Active"),
                                 tr("That save folder is already the active Veshiru save for the "
                                    "selected profile."));
        return;
    }
    if (!Common::FS::SaveImport::ImportSave(save.path, destination)) {
        QMessageBox::warning(this, tr("Import Failed"),
                             tr("Could not copy the selected save data into Veshiru."));
        return;
    }
    QMessageBox::information(
        this, tr("Save Imported"),
        tr("Save data from %1 was copied into Veshiru.").arg(QString::fromStdString(save.emulator)));
    accept();
}
