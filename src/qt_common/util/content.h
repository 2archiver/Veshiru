// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include "common/common_types.h"
#include "frontend_common/data_manager.h"
#include "frontend_common/firmware_manager.h"
#include "qt_common/qt_string_lookup.h"

namespace QtCommon::Content {

//
bool CheckGameFirmware(u64 program_id);

enum class FirmwareInstallResult {
    Success,
    NoNCAs,
    FailedDelete,
    FailedCopy,
    FailedCorrupted,
    CopiedUnreadable,
};

inline const QString GetFirmwareInstallResultString(FirmwareInstallResult result) {
    return LOOKUP_ENUM(result, FwInstallSuccess);
}

/**
 * \brief Get a string representation of a result from InstallKeys.
 * \param result The result code.
 * \return A string representation of the passed result code.
 */
inline const QString GetKeyInstallResultString(FirmwareManager::KeyInstallResult result) {
    return LOOKUP_ENUM(result, KeyInstallSuccess);
}

void InstallFirmware(const QString& location, bool recursive);
QString UnzipFirmwareToTmp(const QString& location);

// Firmware NCAs are catalogued when they are installed, as far as the keys installed then could
// read them. Keys installed since may read more: this registers what nand/system/Contents/
// registered holds that no catalogue lists yet, and returns how many titles it added.
size_t RecoverUnregisteredFirmware();

// Keys are not required: the NCAs are copied either way and catalogued as far as the installed
// keys allow, so a dump newer than the keys (or a user with no keys yet) still lands in NAND.
void InstallFirmware();
void InstallFirmwareZip();

// Keys //
void InstallKeys();

// Content //
void VerifyGameContents(const std::string& game_path);
void VerifyInstalledContents();

void ClearDataDir(FrontendCommon::DataManager::DataDir dir, const std::string& user_id = "");
void ExportDataDir(FrontendCommon::DataManager::DataDir dir, const std::string& user_id = "",
                   const QString& name = QStringLiteral("export"),
                   std::function<void()> callback = {});
void ImportDataDir(FrontendCommon::DataManager::DataDir dir, const std::string& user_id = "",
                   std::function<void()> callback = {});

// Loader //
void configureFilesystemProvider(const std::string& filepath);

/// Registers all launchable games across configured game directories (.nup, .nx, .nsp, .nsz,
/// .xci, .xcz, .nro, .nca, and extracted ExeFS trees) into the frontend ManualContentProvider so
/// Switch HOME Menu (qlaunch) lists and launches the full library even via CLI -qlaunch or with
/// ext_content_from_game_dirs disabled.
void PopulateProviderForHomeMenu();

// Profiles //
void FixProfiles();
} // namespace QtCommon::Content
