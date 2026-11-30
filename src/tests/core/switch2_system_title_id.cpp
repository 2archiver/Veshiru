// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>

#include "core/file_sys/common_funcs.h"
#include "core/hle/service/am/am_types.h"
#include "frontend_common/firmware_manager.h"

// Switch 2 firmware ships the Switch 1 system inventory under ids with the platform byte 0x04;
// the helpers that map between the two must replace that byte, not OR into it.

TEST_CASE("Switch 2 system title id: the platform byte is replaced", "[core][switch2]") {
    CHECK(FileSys::ToSwitch2SystemTitleId(0x0100000000001000) == 0x0400000000001000);
    CHECK(FileSys::ToSwitch2SystemTitleId(0x0100000000001009) == 0x0400000000001009);
    CHECK(FileSys::ToSwitch2SystemTitleId(0x0100000000000809) == 0x0400000000000809);
    CHECK(FileSys::ToSwitch2SystemTitleId(0x0400000000001000) == 0x0400000000001000);
}

TEST_CASE("Firmware platform: a title id's platform byte names the console", "[core][switch2]") {
    using FirmwareManager::FirmwarePlatform;
    CHECK(FirmwareManager::GetTitlePlatform(0x0100000000001000) == FirmwarePlatform::Switch1);
    CHECK(FirmwareManager::GetTitlePlatform(0x0400000000001000) == FirmwarePlatform::Switch2);
    CHECK(FirmwareManager::GetTitlePlatform(0x010074A01BF12000) == FirmwarePlatform::Switch1);
    CHECK(FirmwareManager::GetTitlePlatform(0x040074A01BF12000) == FirmwarePlatform::Switch2);
    CHECK(FirmwareManager::GetTitlePlatform(0) == FirmwarePlatform::None);
    CHECK(FirmwareManager::GetTitlePlatform(0x0800000000000000) == FirmwarePlatform::None);
}

TEST_CASE("Firmware header: a system title id is found wherever it stands in a decrypted header",
          "[core][switch2]") {
    // Bytes 0x200-0x21F of an NCA header: magic, flags, size, then the program id at 0x210.
    std::array<u8, 0x20> header{};
    header[0x10] = 0x00;
    header[0x11] = 0x10;
    header[0x17] = 0x04;
    const auto hit = FirmwareManager::FindSystemTitleIdInHeader(header.data(), header.size());
    REQUIRE(hit.has_value());
    CHECK(hit->first == 0x10);
    CHECK(hit->second == 0x0400000000001000);

    // Garbage: with another console's header key nothing in it looks like a title id.
    std::array<u8, 0xC00> garbage{};
    for (size_t i = 0; i < garbage.size(); ++i) {
        garbage[i] = static_cast<u8>((i * 0x9E3779B1u >> 13) ^ (i * 31u));
    }
    CHECK_FALSE(FirmwareManager::FindSystemTitleIdInHeader(garbage.data(), garbage.size()));

    // A user title (0x0100xxxxxxxxxxxx) and zero are not system titles.
    std::array<u8, 8> user_title{0x00, 0x20, 0xF1, 0x1B, 0xA0, 0x74, 0x00, 0x01};
    CHECK_FALSE(FirmwareManager::FindSystemTitleIdInHeader(user_title.data(), user_title.size()));
    std::array<u8, 8> zero{};
    CHECK_FALSE(FirmwareManager::FindSystemTitleIdInHeader(zero.data(), zero.size()));
}

TEST_CASE("System applet program id: recognized under either platform byte", "[core][switch2]") {
    using Service::AM::IsSystemAppletProgramId;
    CHECK(IsSystemAppletProgramId(static_cast<u64>(Service::AM::AppletProgramId::QLaunch)));
    CHECK(IsSystemAppletProgramId(static_cast<u64>(Service::AM::AppletProgramId::MiiEdit)));
    CHECK(IsSystemAppletProgramId(0x0400000000001000));
    CHECK(IsSystemAppletProgramId(0x0400000000001009));
    CHECK_FALSE(IsSystemAppletProgramId(0x040074A01BF12000)); // a game
    CHECK_FALSE(IsSystemAppletProgramId(0x0100000000000809)); // SystemVersion data archive
    CHECK_FALSE(IsSystemAppletProgramId(0x0100000000010000)); // HOME Menu application
    CHECK_FALSE(IsSystemAppletProgramId(0));
}
