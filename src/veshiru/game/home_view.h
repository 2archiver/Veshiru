// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <vector>

#include <QColor>
#include <QElapsedTimer>
#include <QPersistentModelIndex>
#include <QPixmap>
#include <QRegion>
#include <QString>
#include <QWidget>

#include "common/common_types.h"

class GameListModel;
class QPainter;
class QTimer;
class QVariantAnimation;

/// Veshiru's home screen: one row of square game icons with their names underneath. The selected
/// one carries a moving outline, its play time and its buttons, over a blue backdrop lit by the
/// icon's own colors.
/// Quick settings sit under the row, and the keyboard or a controller reaches all of it.
///
/// Everything is painted here rather than built from child widgets, so a frame of the moving
/// outline repaints only the outline.
class HomeView : public QWidget {
    Q_OBJECT

public:
    /// A quick setting under the row.
    struct Tile {
        QString caption;
        std::function<QString()> value;
        /// Opens the setting's choices next to the tile (global coordinates), or switches it.
        std::function<void(const QRect& anchor)> activate;
        /// For a setting that is a level: one step down (-1) or up (+1).
        std::function<void(int direction)> step;
    };

    explicit HomeView(GameListModel* model, QWidget* parent = nullptr);
    ~HomeView() override;

    void SetTiles(std::vector<Tile> tiles);
    /// A setting shown in a tile changed somewhere else.
    void RefreshTiles();
    /// Text at the bottom left, such as the firmware version.
    void SetFooter(const QString& text);
    /// Gets each key first while the window's header has the focus; returns whether it took it.
    void SetHeaderHandler(std::function<bool(int key)> handler);

    void SetFilter(const QString& text);
    int VisibleCount() const;
    int TotalCount() const;

    void Rebuild();
    void HandleKey(int key);

    QSize minimumSizeHint() const override;

signals:
    void Activated(const QModelIndex& index);
    void MenuRequested(const QModelIndex& index, const QPoint& global_position);
    void FavoriteRequested(u64 program_id);
    /// Up from the row: the header above takes the focus.
    void HeaderRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    struct Entry {
        QPersistentModelIndex index;
        QString path;
        QString title;
        QString status;
        QColor status_color;
        u64 program_id{};
        u64 play_time{};
        bool favorite{};
        bool art_loaded{};
        QPixmap art;
        QPixmap small_art; ///< At the size of the other icons
        QPixmap large_art; ///< At the size of the selected icon
    };

    enum class Zone { Row, Tiles };
    enum class Button { None = -1, Play, Options, Favorite, Count };

    struct Metrics {
        qreal margin;   ///< Left and right edge of the content
        qreal card;     ///< Side of the selected game's icon
        qreal small;    ///< Side of the other icons
        qreal gap;      ///< Between icons
        qreal card_top; ///< Top of the selected icon
        qreal name_top; ///< Top of the names under the icons
        qreal button_top;
        qreal button; ///< Height of Play, Options and Favorite
        qreal tile_top;
        qreal tile_height;
        qreal scale; ///< Text and button scale, 1 at a 720p window
    };

    Metrics Layout() const;
    /// How selected an icon is: 1 for the selected one, moving between two while the row slides.
    qreal Openness(int index) const;
    QRectF CardRect(int index, const Metrics& m) const;
    QRectF NameRect(int index, const Metrics& m) const;
    QRectF ButtonRect(Button button, const Metrics& m) const;
    QRectF TileRect(int index, const Metrics& m) const;
    QRegion OutlineRegion() const;

    int CardAt(const QPointF& point) const;
    Button ButtonAt(const QPointF& point) const;
    int TileAt(const QPointF& point) const;

    void Select(int index);
    void OpenMenu();
    void ActivateTile(int index);
    void ApplyFilter();
    void ScheduleBackdrop();
    void UpdateBackdrop();
    void UpdateOutlineTimer();
    void LoadArt(Entry& entry);
    const QPixmap& ScaledArt(Entry& entry, bool large, const Metrics& m);

    void PaintIcon(QPainter& painter, int index, const Metrics& m);
    void PaintName(QPainter& painter, int index, const Metrics& m);
    /// The selected game's play time and its buttons.
    void PaintSelected(QPainter& painter, const Metrics& m);
    void PaintTiles(QPainter& painter, const Metrics& m);
    void PaintFooter(QPainter& painter, const Metrics& m);

    GameListModel* model;
    std::vector<Entry> entries;  ///< Every game, last played first
    std::vector<size_t> visible; ///< The ones the search shows, as indices into entries
    int selected = 0;            ///< Into visible
    QString filter;
    QString footer;

    std::vector<Tile> tiles;
    Zone zone = Zone::Row;
    int focused_tile = 0;
    bool stepping_tile = false; ///< Left and Right change the focused tile's level

    int hovered_card = -1;
    int hovered_tile = -1;
    Button hovered_button = Button::None;
    Button pressed_button = Button::None;
    int wheel_delta = 0;

    qreal position = 0; ///< The row's place, in cards; whole numbers are a card at rest
    QVariantAnimation* slide = nullptr;

    QPixmap backdrop;
    QPixmap previous_backdrop;
    qreal backdrop_fade = 1;
    QVariantAnimation* fade = nullptr;
    QTimer* backdrop_timer = nullptr;

    QTimer* outline_timer = nullptr;
    QElapsedTimer outline_clock;
    QTimer* rebuild_timer = nullptr;
    std::function<bool(int)> header_handler;
};
