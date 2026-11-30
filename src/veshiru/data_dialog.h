// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <QDialog>
#include <QFutureWatcher>

#include "frontend_common/data_manager.h"
#include "qt_common/qt_string_lookup.h"
#include "ui_data_widget.h"

class QLabel;
class QPushButton;
class QTreeWidget;

namespace Ui {
class DataDialog;
}

class DataWidget;

class DataDialog : public QDialog {
    Q_OBJECT

public:
    explicit DataDialog(QWidget* parent = nullptr);
    ~DataDialog() override;

    static std::filesystem::path FindPreviousVersionTarget();
    static bool PromptAndDeletePreviousVersion(QWidget* parent);

private:
    void UpdateSummary();
    void RefreshAll();
    void OnDeletePreviousVersion();

    std::unique_ptr<Ui::DataDialog> ui;
    std::vector<DataWidget*> m_widgets;
    std::map<FrontendCommon::DataManager::DataDir, u64> m_sizes;
    QLabel* m_total_storage_label = nullptr;
    QLabel* m_disk_space_label = nullptr;
    QLabel* m_prev_version_label = nullptr;
    QPushButton* m_delete_prev_version_button = nullptr;
};

class DataWidget : public QWidget {
    Q_OBJECT
public:
    struct ScanResult {
        u64 total_size = 0;
        std::vector<FrontendCommon::DataManager::DataEntry> entries;
    };

    explicit DataWidget(FrontendCommon::DataManager::DataDir data_dir,
                        QtCommon::StringLookup::StringKey tooltip, const QString& exportName,
                        QWidget* parent = nullptr);
    ~DataWidget() override;

signals:
    void sizeChanged(FrontendCommon::DataManager::DataDir dir, u64 size);

public slots:
    void clear();
    void open();
    void upload();
    void download();

    void scan();

private:
    void OnScanFinished();
    void UpdateItemButtons();
    void OpenSelected();
    void DeleteSelected();
    void ImportSaveForSelected();
    void RestoreSelectedBackup();
    void ClearAllSaveBackups();
    QString FormatEntryTitle(const FrontendCommon::DataManager::DataEntry& entry) const;

    std::unique_ptr<Ui::DataWidget> ui;
    FrontendCommon::DataManager::DataDir m_dir;
    const QString m_exportName;
    QTreeWidget* m_item_list = nullptr;
    QPushButton* m_open_selected_button = nullptr;
    QPushButton* m_delete_selected_button = nullptr;
    QPushButton* m_import_save_button = nullptr;
    QPushButton* m_restore_backup_button = nullptr;
    QPushButton* m_clear_backups_button = nullptr;
    std::vector<FrontendCommon::DataManager::DataEntry> m_entries;
    QFutureWatcher<ScanResult> m_scan_watcher;

    std::optional<std::string> selectProfile();
};
