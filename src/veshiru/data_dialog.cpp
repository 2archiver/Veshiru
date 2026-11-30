// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "veshiru/data_dialog.h"

#include <chrono>
#include <functional>
#include <system_error>

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <fmt/format.h>

#include <applets/qt_profile_select.h>
#include <core/frontend/applets/profile_select.h>

#include "common/fs/path_util.h"
#include "common/fs/save_import.h"
#include "common/logging.h"
#include "core/core.h"
#include "core/file_sys/control_metadata.h"
#include "core/file_sys/patch_manager.h"
#include "frontend_common/data_manager.h"
#include "frontend_common/update_installer.h"
#include "qt_common/abstract/frontend.h"
#include "qt_common/qt_common.h"
#include "qt_common/qt_string_lookup.h"
#include "qt_common/util/content.h"
#include "ui_data_dialog.h"
#include "veshiru/configuration/configuration_shared.h"
#include "veshiru/save_import_dialog.h"
#include "veshiru/util/util.h"

namespace fs = std::filesystem;

namespace {

QString PathToQString(const fs::path& path) {
#ifdef _WIN32
    return QString::fromStdWString(path.wstring());
#else
    return QString::fromStdString(path.string());
#endif
}

QString FormatModifiedTime(fs::file_time_type time) {
    if (time == fs::file_time_type{}) {
        return QStringLiteral("-");
    }
    const auto sys_now = std::chrono::system_clock::now();
    const auto file_now = fs::file_time_type::clock::now();
    const auto sys_time =
        std::chrono::time_point_cast<std::chrono::system_clock::duration>(time - file_now + sys_now);
    const auto seconds =
        std::chrono::duration_cast<std::chrono::seconds>(sys_time.time_since_epoch()).count();
    return QLocale().toString(QDateTime::fromSecsSinceEpoch(seconds).toLocalTime(),
                              QLocale::ShortFormat);
}

std::optional<u64> ParseHexTitleIdInput(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.size() != 16) {
        return std::nullopt;
    }
    bool ok = false;
    const u64 value = trimmed.toULongLong(&ok, 16);
    return ok ? std::make_optional(value) : std::nullopt;
}

} // namespace

fs::path DataDialog::FindPreviousVersionTarget() {
#ifdef __linux__
    const fs::path appimage{qEnvironmentVariable("APPIMAGE").toStdString()};
    if (!appimage.empty() && UpdateInstaller::HasPreviousVersion(appimage)) {
        return appimage;
    }
#endif
#ifdef _WIN32
    const fs::path app_dir{QCoreApplication::applicationDirPath().toStdWString()};
#else
    const fs::path app_dir{QCoreApplication::applicationDirPath().toStdString()};
#endif
    if (!app_dir.empty() && UpdateInstaller::HasPreviousVersion(app_dir)) {
        return app_dir;
    }
    return {};
}

bool DataDialog::PromptAndDeletePreviousVersion(QWidget* parent) {
    const fs::path target = FindPreviousVersionTarget();
    if (target.empty()) {
        QMessageBox::information(parent, tr("Delete Previous Version"),
                                 tr("No previous auto-updated version backup was found."));
        return false;
    }

    const u64 size = UpdateInstaller::PreviousVersionSize(target);
    const QString readable_size =
        QString::fromStdString(FrontendCommon::DataManager::ReadableBytesSize(size));

    const auto answer = QtCommon::Frontend::Question(
        tr("Delete Previous Version"),
        tr("Delete the previous version backup (%1)?\n\n"
           "You will no longer be able to restore the previous version, and your current "
           "installation, settings, and data are not changed.")
            .arg(readable_size),
        QtCommon::Frontend::Yes | QtCommon::Frontend::No);
    if (answer != QtCommon::Frontend::Yes) {
        return false;
    }

    std::error_code ec;
    bool removed = false;
    std::error_code dir_ec;
    if (fs::is_regular_file(UpdateInstaller::PreviousPath(target), dir_ec) && !dir_ec) {
        const UpdateInstaller::Lock lock{UpdateInstaller::LockPath(target)};
        if (!lock.Held()) {
            ec = std::make_error_code(std::errc::device_or_resource_busy);
        } else {
            removed = UpdateInstaller::RemovePreviousVersion(target, ec);
        }
    } else {
        removed = UpdateInstaller::RemovePreviousVersion(target, ec);
    }

    if (!removed) {
        LOG_ERROR(Frontend, "Could not delete the previous version backup: {}", ec.message());
        QtCommon::Frontend::Critical(tr("Failed to delete previous version"),
                                     tr("Could not delete the previous version backup: %1")
                                         .arg(QString::fromStdString(ec.message())));
        return false;
    }

    LOG_INFO(Frontend, "Deleted previous version backup for {} ({})", target.string(),
             readable_size.toStdString());
    QtCommon::Frontend::Information(
        tr("Previous Version Deleted"),
        tr("Deleted the previous version backup and freed %1.").arg(readable_size));
    return true;
}

DataDialog::DataDialog(QWidget* parent) : QDialog(parent), ui(std::make_unique<Ui::DataDialog>()) {
    ui->setupUi(this);

    auto* summary_frame = new QFrame(this);
    summary_frame->setFrameShape(QFrame::StyledPanel);
    auto* summary_layout = new QVBoxLayout(summary_frame);
    summary_layout->setContentsMargins(12, 10, 12, 10);
    summary_layout->setSpacing(6);

    auto* top_row = new QHBoxLayout();
    m_total_storage_label = new QLabel(tr("Total Veshiru Storage: Calculating..."), summary_frame);
    QFont bold_font = m_total_storage_label->font();
    bold_font.setBold(true);
    m_total_storage_label->setFont(bold_font);
    m_disk_space_label = new QLabel(summary_frame);
    auto* refresh_button = new QPushButton(tr("Refresh All"), summary_frame);
    top_row->addWidget(m_total_storage_label);
    top_row->addSpacing(12);
    top_row->addWidget(m_disk_space_label, 1);
    top_row->addWidget(refresh_button);
    summary_layout->addLayout(top_row);

    auto* prev_row = new QHBoxLayout();
    m_prev_version_label = new QLabel(summary_frame);
    m_delete_prev_version_button =
        new QPushButton(tr("Delete Previous Version..."), summary_frame);
    m_delete_prev_version_button->setIcon(QIcon::fromTheme(QStringLiteral("user-trash")));
    prev_row->addWidget(m_prev_version_label, 1);
    prev_row->addWidget(m_delete_prev_version_button);
    summary_layout->addLayout(prev_row);

    ui->verticalLayout->insertWidget(0, summary_frame);

    connect(refresh_button, &QPushButton::clicked, this, &DataDialog::RefreshAll);
    connect(m_delete_prev_version_button, &QPushButton::clicked, this,
            &DataDialog::OnDeletePreviousVersion);

#define WIDGET(label, name)                                                                        \
    {                                                                                              \
        auto* widget = new DataWidget(FrontendCommon::DataManager::DataDir::name,                  \
                                      QtCommon::StringLookup::DataManager##name##Tooltip,          \
                                      QStringLiteral(#name), this);                                \
        m_widgets.push_back(widget);                                                               \
        connect(widget, &DataWidget::sizeChanged, this,                                            \
                [this](FrontendCommon::DataManager::DataDir dir, u64 size) {                       \
                    m_sizes[dir] = size;                                                           \
                    UpdateSummary();                                                               \
                });                                                                                \
        ui->pages->addTab(widget, label);                                                          \
    }

    WIDGET(tr("Saves"), Saves)
    WIDGET(tr("Shaders"), Shaders)
    WIDGET(tr("User NAND"), UserNand)
    WIDGET(tr("System NAND"), SysNand)
    WIDGET(tr("Mods"), Mods)
    WIDGET(tr("Dumps"), Dumps)
    WIDGET(tr("Screenshots"), Screenshots)
    WIDGET(tr("SDMC"), Sdmc)
    WIDGET(tr("Logs"), Logs)

#undef WIDGET

    UpdateSummary();
    ConfigurationShared::FitToScreen(this, QSize(780, 560));
}

DataDialog::~DataDialog() = default;

void DataDialog::UpdateSummary() {
    u64 total_used = 0;
    for (const auto& [dir, size] : m_sizes) {
        total_used += size;
    }
    m_total_storage_label->setText(
        tr("Total Veshiru Data: %1")
            .arg(QString::fromStdString(FrontendCommon::DataManager::ReadableBytesSize(total_used))));

    const auto space = FrontendCommon::DataManager::GetDiskSpace(
        Common::FS::GetEdenPath(Common::FS::EdenPath::EdenDir));
    if (space.capacity > 0) {
        m_disk_space_label->setText(
            tr("Free Disk Space: %1 of %2")
                .arg(QString::fromStdString(
                         FrontendCommon::DataManager::ReadableBytesSize(space.available)),
                     QString::fromStdString(
                         FrontendCommon::DataManager::ReadableBytesSize(space.capacity))));
    } else {
        m_disk_space_label->clear();
    }

    const fs::path prev_target = FindPreviousVersionTarget();
    if (!prev_target.empty()) {
        const u64 prev_size = UpdateInstaller::PreviousVersionSize(prev_target);
        m_prev_version_label->setText(
            tr("Previous Auto-Update Version: %1 (rollback copy kept after update)")
                .arg(QString::fromStdString(
                    FrontendCommon::DataManager::ReadableBytesSize(prev_size))));
        m_delete_prev_version_button->setEnabled(true);
    } else {
        m_prev_version_label->setText(tr("Previous Auto-Update Version: None (0 B)"));
        m_delete_prev_version_button->setEnabled(false);
    }
}

void DataDialog::RefreshAll() {
    for (auto* widget : m_widgets) {
        widget->scan();
    }
    UpdateSummary();
}

void DataDialog::OnDeletePreviousVersion() {
    if (PromptAndDeletePreviousVersion(this)) {
        UpdateSummary();
    }
}

DataWidget::DataWidget(FrontendCommon::DataManager::DataDir data_dir,
                       QtCommon::StringLookup::StringKey tooltip, const QString& exportName,
                       QWidget* parent)
    : QWidget(parent), ui(std::make_unique<Ui::DataWidget>()), m_dir(data_dir),
      m_exportName(exportName) {
    ui->setupUi(this);

    ui->tooltip->setText(QtCommon::StringLookup::Lookup(tooltip));

    ui->clear->setIcon(QIcon::fromTheme(QStringLiteral("user-trash")));
    ui->open->setIcon(QIcon::fromTheme(QStringLiteral("folder")));
    ui->upload->setIcon(QIcon::fromTheme(QStringLiteral("upload")));
    ui->download->setIcon(QIcon::fromTheme(QStringLiteral("download")));

    m_item_list = new QTreeWidget(this);
    m_item_list->setColumnCount(4);
    m_item_list->setHeaderLabels({tr("Item / Title"), tr("Type"), tr("Modified"), tr("Size")});
    m_item_list->setRootIsDecorated(false);
    m_item_list->setAlternatingRowColors(true);
    m_item_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_item_list->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_item_list->header()->setStretchLastSection(false);
    m_item_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_item_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_item_list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_item_list->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    ui->gridLayout->addWidget(m_item_list, 2, 0);
    ui->gridLayout->setRowStretch(2, 1);

    auto* item_actions = new QHBoxLayout();
    m_open_selected_button = new QPushButton(tr("Open Selected"), this);
    m_delete_selected_button = new QPushButton(tr("Delete Selected"), this);
    m_open_selected_button->setEnabled(false);
    m_delete_selected_button->setEnabled(false);
    item_actions->addWidget(m_open_selected_button);
    item_actions->addWidget(m_delete_selected_button);

    if (m_dir == FrontendCommon::DataManager::DataDir::Saves) {
        m_import_save_button = new QPushButton(tr("Import Save Data..."), this);
        m_restore_backup_button = new QPushButton(tr("Restore Backup"), this);
        m_clear_backups_button = new QPushButton(tr("Delete All Backups"), this);
        m_restore_backup_button->setEnabled(false);
        m_clear_backups_button->setEnabled(false);
        item_actions->addWidget(m_import_save_button);
        item_actions->addWidget(m_restore_backup_button);
        item_actions->addWidget(m_clear_backups_button);

        connect(m_import_save_button, &QPushButton::clicked, this,
                &DataWidget::ImportSaveForSelected);
        connect(m_restore_backup_button, &QPushButton::clicked, this,
                &DataWidget::RestoreSelectedBackup);
        connect(m_clear_backups_button, &QPushButton::clicked, this,
                &DataWidget::ClearAllSaveBackups);
    }

    item_actions->addStretch(1);
    ui->gridLayout->addLayout(item_actions, 3, 0);

    connect(&m_scan_watcher, &QFutureWatcher<ScanResult>::finished, this,
            &DataWidget::OnScanFinished);
    connect(m_item_list, &QTreeWidget::itemSelectionChanged, this,
            &DataWidget::UpdateItemButtons);
    connect(m_item_list, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem*, int) { OpenSelected(); });
    connect(m_open_selected_button, &QPushButton::clicked, this, &DataWidget::OpenSelected);
    connect(m_delete_selected_button, &QPushButton::clicked, this, &DataWidget::DeleteSelected);

    connect(ui->clear, &QPushButton::clicked, this, &DataWidget::clear);
    connect(ui->open, &QPushButton::clicked, this, &DataWidget::open);
    connect(ui->upload, &QPushButton::clicked, this, &DataWidget::upload);
    connect(ui->download, &QPushButton::clicked, this, &DataWidget::download);

    scan();
}

DataWidget::~DataWidget() {
    if (m_scan_watcher.isRunning()) {
        m_scan_watcher.waitForFinished();
    }
}

void DataWidget::clear() {
    std::optional<std::string> user_id = selectProfile();
    if (!user_id)
        return;
    QtCommon::Content::ClearDataDir(m_dir, user_id.value());
    scan();
}

void DataWidget::open() {
    std::optional<std::string> user_id = selectProfile();
    if (!user_id)
        return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(
        FrontendCommon::DataManager::GetDataDirString(m_dir, user_id.value()))));
}

void DataWidget::upload() {
    std::optional<std::string> user_id = selectProfile();
    if (!user_id)
        return;
    QtCommon::Content::ExportDataDir(m_dir, user_id.value(), m_exportName);
}

void DataWidget::download() {
    std::optional<std::string> user_id = selectProfile();
    if (!user_id)
        return;
    QtCommon::Content::ImportDataDir(m_dir, user_id.value(), std::bind(&DataWidget::scan, this));
}

void DataWidget::scan() {
    if (m_scan_watcher.isRunning()) {
        m_scan_watcher.waitForFinished();
    }
    ui->size->setText(tr("Calculating..."));
    const auto dir = m_dir;
    m_scan_watcher.setFuture(QtConcurrent::run([dir]() {
        return ScanResult{
            .total_size = FrontendCommon::DataManager::DataDirSize(dir),
            .entries = FrontendCommon::DataManager::ListDataDirEntries(dir),
        };
    }));
}

QString DataWidget::FormatEntryTitle(const FrontendCommon::DataManager::DataEntry& entry) const {
    if (entry.title_id != 0 && QtCommon::system != nullptr) {
        const FileSys::PatchManager pm{entry.title_id,
                                       QtCommon::system->GetFileSystemController(),
                                       QtCommon::system->GetContentProvider()};
        const auto control = pm.GetControlMetadata().first;
        if (control != nullptr) {
            const std::string app_name = control->GetApplicationName();
            if (!app_name.empty()) {
                return QStringLiteral("%1 (%2)").arg(
                    QString::fromStdString(app_name),
                    QString::fromStdString(fmt::format("{:016X}", entry.title_id)));
            }
        }
    }
    return QString::fromStdString(entry.name);
}

void DataWidget::OnScanFinished() {
    auto result = m_scan_watcher.result();
    ui->size->setText(
        QString::fromStdString(FrontendCommon::DataManager::ReadableBytesSize(result.total_size)));

    m_item_list->clear();
    m_entries = std::move(result.entries);
    bool has_backups = false;
    for (std::size_t i = 0; i < m_entries.size(); ++i) {
        const auto& entry = m_entries[i];
        if (entry.is_backup) {
            has_backups = true;
        }
        auto* item = new QTreeWidgetItem(m_item_list);
        item->setText(0, FormatEntryTitle(entry));
        item->setText(1, QString::fromStdString(entry.detail));
        item->setText(2, FormatModifiedTime(entry.modified));
        item->setText(
            3, QString::fromStdString(FrontendCommon::DataManager::ReadableBytesSize(entry.size)));
        item->setToolTip(0, PathToQString(entry.path));
        item->setToolTip(1, PathToQString(entry.path));
        item->setData(0, Qt::UserRole, static_cast<int>(i));
    }
    if (m_item_list->topLevelItemCount() > 0) {
        m_item_list->setCurrentItem(m_item_list->topLevelItem(0));
    }
    if (m_clear_backups_button != nullptr) {
        m_clear_backups_button->setEnabled(has_backups);
    }
    UpdateItemButtons();
    emit sizeChanged(m_dir, result.total_size);
}

void DataWidget::UpdateItemButtons() {
    auto* item = m_item_list->currentItem();
    if (!item) {
        m_open_selected_button->setEnabled(false);
        m_delete_selected_button->setEnabled(false);
        if (m_restore_backup_button != nullptr) {
            m_restore_backup_button->setEnabled(false);
        }
        return;
    }
    const int index = item->data(0, Qt::UserRole).toInt();
    if (index < 0 || static_cast<std::size_t>(index) >= m_entries.size()) {
        m_open_selected_button->setEnabled(false);
        m_delete_selected_button->setEnabled(false);
        if (m_restore_backup_button != nullptr) {
            m_restore_backup_button->setEnabled(false);
        }
        return;
    }
    const auto& entry = m_entries[static_cast<std::size_t>(index)];
    m_open_selected_button->setEnabled(true);
    m_delete_selected_button->setEnabled(true);
    if (m_restore_backup_button != nullptr) {
        m_restore_backup_button->setEnabled(entry.is_backup && entry.title_id != 0);
    }
}

void DataWidget::OpenSelected() {
    auto* item = m_item_list->currentItem();
    if (!item) {
        return;
    }
    const int index = item->data(0, Qt::UserRole).toInt();
    if (index < 0 || static_cast<std::size_t>(index) >= m_entries.size()) {
        return;
    }
    const auto& entry = m_entries[static_cast<std::size_t>(index)];
    std::error_code ec;
    const fs::path open_path =
        fs::is_directory(entry.path, ec) ? entry.path : entry.path.parent_path();
    QDesktopServices::openUrl(QUrl::fromLocalFile(PathToQString(open_path)));
}

void DataWidget::DeleteSelected() {
    auto* item = m_item_list->currentItem();
    if (!item) {
        return;
    }
    const int index = item->data(0, Qt::UserRole).toInt();
    if (index < 0 || static_cast<std::size_t>(index) >= m_entries.size()) {
        return;
    }
    const auto& entry = m_entries[static_cast<std::size_t>(index)];
    if (m_dir == FrontendCommon::DataManager::DataDir::Saves && !entry.is_backup &&
        QtCommon::system != nullptr && QtCommon::system->IsPoweredOn()) {
        QMessageBox::information(this, tr("Delete Save Data"),
                                 tr("Stop the running game before deleting active save data."));
        return;
    }
    const QString title = FormatEntryTitle(entry);
    const QString size_str =
        QString::fromStdString(FrontendCommon::DataManager::ReadableBytesSize(entry.size));
    const auto answer = QMessageBox::question(
        this, tr("Delete Selected Item"),
        tr("Delete \"%1\" (%2)?\n\n%3").arg(title, size_str, PathToQString(entry.path)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    if (!FrontendCommon::DataManager::RemoveDataEntry(m_dir, entry.path)) {
        QMessageBox::warning(this, tr("Delete Failed"),
                             tr("Could not delete the selected item."));
        return;
    }
    scan();
}

void DataWidget::ImportSaveForSelected() {
    if (QtCommon::system != nullptr && QtCommon::system->IsPoweredOn()) {
        QMessageBox::information(this, tr("Import Save Data"),
                                 tr("Stop the running game before importing save data."));
        return;
    }
    u64 title_id = 0;
    if (auto* item = m_item_list->currentItem()) {
        const int index = item->data(0, Qt::UserRole).toInt();
        if (index >= 0 && static_cast<std::size_t>(index) < m_entries.size()) {
            title_id = m_entries[static_cast<std::size_t>(index)].title_id;
        }
    }
    if (title_id == 0) {
        bool ok = false;
        const QString input = QInputDialog::getText(
            this, tr("Import Save Data"),
            tr("Enter the 16-digit hexadecimal Title ID (e.g. 0100000000010000):"),
            QLineEdit::Normal, QString{}, &ok);
        if (!ok) {
            return;
        }
        const auto parsed = ParseHexTitleIdInput(input);
        if (!parsed || *parsed == 0) {
            QMessageBox::warning(this, tr("Invalid Title ID"),
                                 tr("Please enter a valid 16-digit hexadecimal Title ID."));
            return;
        }
        title_id = *parsed;
    }
    SaveImportDialog dialog(title_id, this);
    if (dialog.exec() == QDialog::Accepted) {
        scan();
    }
}

void DataWidget::RestoreSelectedBackup() {
    if (QtCommon::system != nullptr && QtCommon::system->IsPoweredOn()) {
        QMessageBox::information(this, tr("Restore Save Backup"),
                                 tr("Stop the running game before restoring save data."));
        return;
    }
    auto* item = m_item_list->currentItem();
    if (!item) {
        return;
    }
    const int index = item->data(0, Qt::UserRole).toInt();
    if (index < 0 || static_cast<std::size_t>(index) >= m_entries.size()) {
        return;
    }
    const auto& entry = m_entries[static_cast<std::size_t>(index)];
    if (!entry.is_backup || entry.title_id == 0) {
        return;
    }
    const fs::path destination =
        entry.path.parent_path() / fmt::format("{:016X}", entry.title_id);
    const auto answer = QMessageBox::question(
        this, tr("Restore Save Backup"),
        tr("Restore \"%1\" (%2) to %3?\n\nAny current save in that folder will be backed up "
           "before restoring.")
            .arg(FormatEntryTitle(entry), QString::fromStdString(entry.detail),
                 PathToQString(destination)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    if (!Common::FS::SaveImport::ImportSave(entry.path, destination)) {
        QMessageBox::warning(this, tr("Restore Failed"),
                             tr("Could not restore the selected save backup."));
        return;
    }
    QMessageBox::information(this, tr("Save Backup Restored"),
                             tr("The selected save backup was restored."));
    scan();
}

void DataWidget::ClearAllSaveBackups() {
    u64 backup_bytes = 0;
    std::size_t backup_count = 0;
    for (const auto& entry : m_entries) {
        if (entry.is_backup) {
            backup_bytes += entry.size;
            ++backup_count;
        }
    }
    if (backup_count == 0) {
        return;
    }
    const QString size_str =
        QString::fromStdString(FrontendCommon::DataManager::ReadableBytesSize(backup_bytes));
    const auto answer = QMessageBox::question(
        this, tr("Delete All Save Backups"),
        tr("Delete %1 save backup folder(s) (%2)?\n\nActive game saves will not be changed.")
            .arg(backup_count)
            .arg(size_str),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    const u64 freed = FrontendCommon::DataManager::ClearSaveBackups();
    QMessageBox::information(
        this, tr("Save Backups Deleted"),
        tr("Deleted save backups and freed %1.")
            .arg(QString::fromStdString(FrontendCommon::DataManager::ReadableBytesSize(freed))));
    scan();
}

std::optional<std::string> DataWidget::selectProfile() {
    std::string user_id{};
    if (m_dir == FrontendCommon::DataManager::DataDir::Saves) {
        user_id = GetProfileIDString();
        if (user_id.empty())
            return std::nullopt;
    }

    return user_id;
}
