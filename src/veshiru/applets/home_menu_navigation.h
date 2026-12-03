// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>

#include "common/settings_input.h"

namespace HomeMenuNavigation {

enum class Action {
    None,
    Options,
    Style,
    PreviousCategory,
    NextCategory,
    Theme,
    Favorite,
};

constexpr Action ButtonAction(Settings::NativeButton::Values button) {
    switch (button) {
    case Settings::NativeButton::X:
        return Action::Options;
    case Settings::NativeButton::Y:
        return Action::Style;
    case Settings::NativeButton::L:
        return Action::PreviousCategory;
    case Settings::NativeButton::R:
        return Action::NextCategory;
    case Settings::NativeButton::Plus:
        return Action::Theme;
    case Settings::NativeButton::Minus:
        return Action::Favorite;
    default:
        return Action::None;
    }
}

constexpr int SheetActionCount = 5;
constexpr int Switch2DockActionCount = 10;

constexpr int MoveSheetSelection(int selection, int delta) {
    return std::clamp(selection + delta, 0, SheetActionCount - 1);
}

constexpr int MoveSwitch2DockSelection(int selection, int delta) {
    return std::clamp(selection + delta, 0, Switch2DockActionCount - 1);
}

} // namespace HomeMenuNavigation
