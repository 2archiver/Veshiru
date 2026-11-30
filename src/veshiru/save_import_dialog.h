// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Lichii Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <vector>

#include <QDialog>

#include "common/common_types.h"
#include "common/fs/save_import.h"

class QComboBox;
class QPushButton;
class QTreeWidget;

class SaveImportDialog final : public QDialog {
    Q_OBJECT

public:
    explicit SaveImportDialog(u64 title_id, QWidget* parent = nullptr);

private:
    void PopulateProfileBox();
    void RefreshSaveList();
    void AppendSaves(std::vector<Common::FS::SaveImport::FoundSave> found);
    void UpdateSelectionButtons();
    void OnBrowse();
    void OnDeleteSelectedBackup();
    void OnImport();
    std::filesystem::path DestinationPath(bool device) const;

    u64 title_id;
    std::vector<Common::FS::SaveImport::FoundSave> saves;
    QTreeWidget* list = nullptr;
    QComboBox* profile_box = nullptr;
    QPushButton* import_button = nullptr;
    QPushButton* delete_backup_button = nullptr;
};
