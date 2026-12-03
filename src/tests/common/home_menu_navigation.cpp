// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "veshiru/applets/home_menu_navigation.h"

TEST_CASE("HOME Menu maps additional Switch controls", "[home-menu][controller]") {
    using HomeMenuNavigation::Action;
    using HomeMenuNavigation::ButtonAction;
    CHECK(ButtonAction(Settings::NativeButton::X) == Action::Options);
    CHECK(ButtonAction(Settings::NativeButton::Y) == Action::Style);
    CHECK(ButtonAction(Settings::NativeButton::L) == Action::PreviousCategory);
    CHECK(ButtonAction(Settings::NativeButton::R) == Action::NextCategory);
    CHECK(ButtonAction(Settings::NativeButton::Plus) == Action::Theme);
    CHECK(ButtonAction(Settings::NativeButton::Minus) == Action::Favorite);
    CHECK(ButtonAction(Settings::NativeButton::A) == Action::None);
    CHECK(ButtonAction(Settings::NativeButton::B) == Action::None);
}

TEST_CASE("HOME Menu sheet navigation stays within its actions", "[home-menu][controller]") {
    using HomeMenuNavigation::MoveSheetSelection;
    CHECK(MoveSheetSelection(0, -1) == 0);
    CHECK(MoveSheetSelection(0, 1) == 1);
    CHECK(MoveSheetSelection(3, 1) == 4);
    CHECK(MoveSheetSelection(4, 1) == 4);
    CHECK(MoveSheetSelection(4, -1) == 3);
}

TEST_CASE("Switch 2 HOME dock navigation stays within its actions", "[home-menu][controller]") {
    using HomeMenuNavigation::MoveSwitch2DockSelection;
    CHECK(MoveSwitch2DockSelection(0, -1) == 0);
    CHECK(MoveSwitch2DockSelection(0, 1) == 1);
    CHECK(MoveSwitch2DockSelection(8, 1) == 9);
    CHECK(MoveSwitch2DockSelection(9, 1) == 9);
    CHECK(MoveSwitch2DockSelection(9, -1) == 8);
}
