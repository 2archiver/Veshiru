// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

#include <QColor>
#include <QDialog>
#include <QElapsedTimer>
#include <QHash>
#include <QPixmap>
#include <QPointF>
#include <QRectF>
#include <QString>

#include "common/common_types.h"
#include "veshiru/game/game_list.h"

namespace Core {
class System;
}

struct SDL_AudioStream;
class ControllerNavigation;
class GameListModel;
class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;
class QTimer;
class QWheelEvent;

/// Built-in Switch 2-inspired HOME Menu applet (firmware-free custom frontend).
/// Renders the Switch 2 horizontal tile row, user profile badges, status cluster,
/// 10-icon bottom dock (including live Light/Dark theme toggle via System Settings and
/// Veshiru Screenshots Album via the Album icon), per-game options sheet, and controller input.
class QtHomeMenuDialog final : public QDialog {
    Q_OBJECT

public:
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

    struct ScreenshotEntry {
        QString file_path;
        QString title;
        QString date_text;
    };

    explicit QtHomeMenuDialog(Core::System& system, GameListModel* model,
                              QWidget* parent = nullptr);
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

    struct ProfileBadge {
        QString name;
        QPixmap avatar;
    };

    /// Interface sounds. All are synthesized in code (original, no sampled audio).
    enum class Cue { Move, Edge, Confirm, Back };
    void PlayCue(Cue cue);
    void ReloadEntries();
    QString SelectedPath() const;
    void RebuildFilteredEntries(const QString& previous_path);
    void ClampSelection();
    void MoveSelection(int delta_x, int delta_y = 0);
    void ToggleTheme();
    void CycleCategory(int delta);
    void CycleUserProfile(int target_index = -1);
    void LaunchSelected();
    void ToggleFavoriteSelected();
    void ActivateSheetAction(int index);
    void ActivateSwitch2DockAction(int index);
    void OpenScreenshotsAlbum();
    void LoadScreenshots();
    void OpenScreenshotsFolder();
    void OpenScreenshotInViewer(int index);
    void RefreshProfileBadge();
    QPixmap GetArtForEntry(const GameEntry& entry, int target_size);
    QPixmap GetScreenshotThumbnail(const QString& file_path, int width, int height);
    QPixmap GetScreenshotFull(const QString& file_path);
    double ComputeTargetScrollPx() const;

    /// The row of games, in window coordinates before scrolling.
    struct RowMetrics {
        double tile;
        double step;
        double left;
        double top;
        double radius;
    };
    RowMetrics Row() const;
    /// 1 at 1280x720, the size the text and icon sizes are written for.
    double UiScale() const;

    QRectF DockRect() const;
    QPointF DockButtonCenter(int index) const;
    /// The dock button closest to the selected game, where Down goes.
    int DockIndexBelowGame() const;

    /// Knocks the focus ring against the end of a row.
    void Bump(int delta_x, int delta_y);
    QPointF BumpOffset() const;

    /// Charge and power state, read again every few seconds.
    void RefreshBattery();

    void UpdateAnimations();
    void PaintSwitch2Home(QPainter& p);
    void PaintTopBar(QPainter& p);
    void PaintTileRow(QPainter& p);
    void PaintSwitch2Dock(QPainter& p);
    void PaintFooter(QPainter& p);
    void PaintControllerStatus(QPainter& p, const QPointF& bottom_left);
    void PaintGameSheet(QPainter& p);
    void PaintScreenshotsAlbum(QPainter& p);
    void PaintNoticeOverlay(QPainter& p);

    SDL_AudioStream* cue_stream = nullptr;
    Core::System& system;
    GameListModel* model = nullptr;
    ControllerNavigation* controller_navigation = nullptr;
    QTimer* anim_timer = nullptr;

    std::vector<GameEntry> all_entries;
    std::vector<int> filtered_indices;
    QHash<QString, QPixmap> art_cache;

    std::vector<ScreenshotEntry> screenshots;
    QHash<QString, QPixmap> album_thumb_cache;
    QPixmap full_screenshot_pixmap;
    QString full_screenshot_path;

    FilterCategory category = FilterCategory::All;
    bool dark_theme = true;

    int selected_idx = 0;
    int selected_sheet_action = 0;
    int selected_dock_action = -1;
    int hovered_tile_idx = -1;
    int hovered_dock_idx = -1;
    QString hovered_action;

    bool sheet_open = false;
    bool album_open = false;
    bool album_viewer_open = false;
    int selected_album_idx = 0;
    double album_scroll_row = 0.0;
    double target_album_scroll_row = 0.0;

    bool notice_open = false;
    int notice_dock_idx = -1;
    QString notice_title;
    QString notice_body;

    double scroll_px = 0.0;
    double target_scroll_px = 0.0;
    /// How far the focus ring's colors have turned, in radians, from focus_clock.
    double focus_phase = 0.0;
    QElapsedTimer focus_clock;
    /// 0 -> 1: the ring fading in around a newly focused tile.
    double select_lift = 1.0;
    QPointF bump;
    QElapsedTimer bump_clock;

    /// 0 to 100, or -1 when this PC has no battery.
    int battery_percent = -1;
    bool battery_charging = false;
    QElapsedTimer battery_clock;

    int lift_idx = -1;
    int lift_dock = -1;
    double sheet_anim = 0.0;

    std::vector<ProfileBadge> profiles;
    int active_profile_pos = 0;

    std::vector<HitTarget> tile_targets;
    std::vector<HitTarget> ui_targets;
};
