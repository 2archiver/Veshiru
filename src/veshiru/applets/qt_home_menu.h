// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <vector>

#include <QDialog>
#include <QHash>
#include <QPixmap>
#include <QRectF>
#include <QString>

#include "common/common_types.h"
#include "veshiru/game/game_list.h"

namespace Core {
class System;
}

class ControllerNavigation;
class GameListModel;
class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;
class QTimer;
class QWheelEvent;

/// Built-in nx2-flow (Olmectron/nx2-flow) Switch 1-style HOME Menu applet.
/// Default layout matches Switch 1's horizontal HOME Menu row with cyan focus ring, floating
/// title, bottom circular action dock, profile pill, and per-game sheet, while also letting
/// users switch live between Home, Shelf, Coverflow, Grid, and Carousel styles.
class QtHomeMenuDialog final : public QDialog {
    Q_OBJECT

public:
    enum class Presentation {
        Nx2Flow,
        Switch2,
    };

    enum class FlowStyle : u32 {
        Home = 0,
        Shelf = 1,
        Coverflow = 2,
        Grid = 3,
        Carousel = 4,
    };

    enum class FlowTheme : u32 {
        VeshiruBlue = 0,
        SwitchDark = 1,
        SwitchLight = 2,
    };

    enum class FilterCategory {
        All = 0,
        Switch2 = 1,
        Switch1 = 2,
        Favorites = 3,
    };

    struct GameEntry {
        u64 program_id = 0;
        QString title;
        QString file_path;
        QString file_type;
        QString version;
        QString size_text;
        QString play_time_text;
        QString compat_text;
        QColor compat_color;
        QByteArray raw_icon_bytes;
        bool is_switch2 = false;
        bool is_favorite = false;
        bool is_missing = false;
    };

    explicit QtHomeMenuDialog(Core::System& system, GameListModel* model, QWidget* parent = nullptr,
                              Presentation presentation = Presentation::Nx2Flow);
    ~QtHomeMenuDialog() override;

signals:
    void LaunchGameRequested(const QString& file_path, u64 program_id);
    void ToggleFavoriteRequested(u64 program_id);
    void OpenFolderRequested(u64 program_id, GameListOpenTarget target,
                             const std::string& game_path);
    void ConfigureGameRequested(const std::string& file_path);
    void ConfigureEmulatorRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    struct HitTarget {
        QRectF rect;
        int index = -1;
        QString action;
    };

    void ReloadEntries();
    QString SelectedPath() const;
    void RebuildFilteredEntries(const QString& previous_path);
    void ClampSelection();
    void MoveSelection(int delta_x, int delta_y = 0);
    void CycleStyle();
    void CycleTheme();
    void CycleCategory(int delta);
    void CycleUserProfile();
    void LaunchSelected();
    void ToggleFavoriteSelected();
    void ActivateSheetAction(int index);
    void ActivateSwitch2DockAction();
    void RefreshProfileBadge();
    QPixmap GetArtForEntry(const GameEntry& entry, int target_size, bool prefer_boxart);

    void UpdateAnimations();
    void PaintBackground(QPainter& p);
    void PaintTopBar(QPainter& p);
    void PaintCategoryPills(QPainter& p);
    void PaintHomeStyle(QPainter& p);
    void PaintShelfOrCoverflowStyle(QPainter& p, bool coverflow);
    void PaintGridStyle(QPainter& p);
    void PaintCarouselStyle(QPainter& p);
    void PaintBottomDock(QPainter& p);
    void PaintGameSheet(QPainter& p);
    void PaintEmptyState(QPainter& p);
    void PaintSwitch2Home(QPainter& p);
    void PaintSwitch2Dock(QPainter& p);

    Core::System& system;
    GameListModel* model = nullptr;
    Presentation presentation = Presentation::Nx2Flow;
    ControllerNavigation* controller_navigation = nullptr;
    QTimer* anim_timer = nullptr;

    std::vector<GameEntry> all_entries;
    std::vector<int> filtered_indices;
    QHash<QString, QPixmap> art_cache;

    FlowStyle style = FlowStyle::Home;
    FlowTheme theme = FlowTheme::VeshiruBlue;
    FilterCategory category = FilterCategory::All;

    int selected_idx = 0;
    int selected_sheet_action = 0;
    int selected_dock_action = -1;
    int hovered_tile_idx = -1;
    QString hovered_action;
    bool sheet_open = false;

    double scroll_pos = 0.0;
    double target_scroll_pos = 0.0;
    double focus_phase = 0.0;
    double sheet_anim = 0.0;

    QString profile_name;
    QPixmap profile_avatar;

    std::vector<HitTarget> tile_targets;
    std::vector<HitTarget> ui_targets;
};
