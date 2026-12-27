// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include <QApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QStandardItem>
#include <QTimer>
#include <QVariantAnimation>
#include <QWheelEvent>

#include "core/launch_timestamp_cache.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/game_list/game_list_p.h"
#include "qt_common/game_list/model.h"
#include "qt_common/game_list/satsuma_compat.h"
#include "veshiru/game/common.h"
#include "veshiru/game/controller_glyphs.h"
#include "veshiru/game/home_view.h"
#include "veshiru/game/moving_outline.h"

namespace {

// The palette of dist/qt_themes/veshiru/style.qss. The home screen keeps it in every theme.
const QColor TextPrimary{0xff, 0xff, 0xff};
const QColor TextSecondary{0xb4, 0xc8, 0xe8};
const QColor TextMuted{0x8f, 0xaa, 0xd4};
const QColor OnAccent{0x04, 0x12, 0x2e};
const QColor AccentLight{0x5c, 0xc8, 0xff};
const QColor Accent{0x4a, 0x95, 0xff};
const QColor EdgeLine{0x96, 0xc3, 0xff};

/// The outline's stroke, and its distance from the card.
constexpr qreal OutlineWidth = 4;
constexpr qreal OutlineGap = 6;
/// How far the glow around the outline reaches.
constexpr int OutlineReach = 16;
constexpr qreal CardRadius = 22;
constexpr qreal ClosedCardRadius = 18;
/// Cards further than this from the selected one drop their scaled covers.
constexpr int KeptCards = 12;

QFont Sized(QFont font, qreal pixels, QFont::Weight weight = QFont::Normal) {
    font.setPixelSize(std::max(9, qRound(pixels)));
    font.setWeight(weight);
    return font;
}

QColor WithAlpha(QColor color, int alpha) {
    color.setAlpha(alpha);
    return color;
}

QPainterPath RoundedPath(const QRectF& rect, qreal radius) {
    QPainterPath path;
    path.addRoundedRect(rect, radius, radius);
    return path;
}

QPolygonF StarShape(const QPointF& center, qreal radius) {
    QPolygonF star;
    for (int i = 0; i < 10; ++i) {
        const qreal angle = -1.5707963 + i * 0.6283185;
        const qreal length = i % 2 == 0 ? radius : radius * 0.44;
        star << center + QPointF(std::cos(angle) * length, std::sin(angle) * length);
    }
    return star;
}

QRect ToRect(const QRectF& rect) {
    return rect.toAlignedRect();
}

} // Anonymous namespace

HomeView::HomeView(GameListModel* model_, QWidget* parent) : QWidget{parent}, model{model_} {
    setObjectName(QStringLiteral("HomeView"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    slide = new QVariantAnimation(this);
    slide->setDuration(260);
    slide->setEasingCurve(QEasingCurve::OutCubic);
    connect(slide, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        position = value.toReal();
        update();
    });

    fade = new QVariantAnimation(this);
    fade->setDuration(320);
    fade->setStartValue(0.0);
    fade->setEndValue(1.0);
    connect(fade, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        backdrop_fade = value.toReal();
        update();
    });
    connect(fade, &QVariantAnimation::finished, this, [this] { previous_backdrop = {}; });

    // A backdrop is made once the row settles, so holding a direction stays smooth.
    backdrop_timer = new QTimer(this);
    backdrop_timer->setSingleShot(true);
    backdrop_timer->setInterval(140);
    connect(backdrop_timer, &QTimer::timeout, this, &HomeView::UpdateBackdrop);

    // The outline moves by the clock, not by the tick, so a late timer does not slow it down.
    outline_timer = new QTimer(this);
    outline_timer->setTimerType(Qt::PreciseTimer);
    outline_timer->setInterval(16);
    connect(outline_timer, &QTimer::timeout, this, [this] { update(OutlineRegion()); });
    outline_clock.start();

    // The list fills row by row: one rebuild once the rows stop arriving.
    rebuild_timer = new QTimer(this);
    rebuild_timer->setSingleShot(true);
    rebuild_timer->setInterval(80);
    connect(rebuild_timer, &QTimer::timeout, this, &HomeView::Rebuild);
    const auto schedule = [this] {
        if (isVisible()) {
            rebuild_timer->start();
        }
    };
    connect(model, &QAbstractItemModel::rowsInserted, this, schedule);
    connect(model, &QAbstractItemModel::rowsRemoved, this, schedule);
    connect(model, &QAbstractItemModel::modelReset, this, schedule);
    connect(model, &QAbstractItemModel::dataChanged, this, schedule);

    connect(qApp, &QApplication::focusChanged, this, [this] { UpdateOutlineTimer(); });
}

HomeView::~HomeView() = default;

void HomeView::SetTiles(std::vector<Tile> tiles_) {
    tiles = std::move(tiles_);
    focused_tile = 0;
    update();
}

void HomeView::RefreshTiles() {
    if (!tiles.empty()) {
        const Metrics m = Layout();
        update(ToRect(TileRect(0, m).united(TileRect(static_cast<int>(tiles.size()) - 1, m))));
    }
}

void HomeView::SetFooter(const QString& text) {
    if (footer != text) {
        footer = text;
        update();
    }
}

void HomeView::SetHeaderHandler(std::function<bool(int)> handler) {
    header_handler = std::move(handler);
}

int HomeView::VisibleCount() const {
    return static_cast<int>(visible.size());
}

int HomeView::TotalCount() const {
    return static_cast<int>(entries.size());
}

QSize HomeView::minimumSizeHint() const {
    return {480, 320};
}

// ---- Entries ----

void HomeView::Rebuild() {
    const QString selected_path =
        selected < VisibleCount() ? entries[visible[selected]].path : QString{};

    entries.clear();
    for (int row = 0; row < model->rowCount(); ++row) {
        const QModelIndex index = model->index(row, GameListModel::COLUMN_NAME);
        if (index.data(GameListItem::TypeRole).value<GameListItemType>() !=
            GameListItemType::Game) {
            continue;
        }
        Entry entry;
        entry.index = index;
        entry.path = index.data(GameListItemPath::FullPathRole).toString();
        entry.title = index.data(GameListItemPath::TitleRole).toString().trimmed();
        if (entry.title.isEmpty()) {
            entry.title = index.data(Qt::DisplayRole).toString().section(QLatin1Char('\n'), 0, 0);
        }
        entry.program_id = index.data(GameListItemPath::ProgramIdRole).toULongLong();
        entry.favorite = UISettings::values.favorited_ids.contains(entry.program_id);
        entry.play_time = index.siblingAtColumn(GameListModel::COLUMN_PLAY_TIME)
                              .data(GameListItemPlayTime::PlayTimeRole)
                              .toULongLong();
        entry.status = index.siblingAtColumn(GameListModel::COLUMN_COMPAT).data().toString();
        if (const auto compat = QtCommon::Game::FindSatsumaCompat(entry.program_id)) {
            entry.status_color = QColor(QString::fromLatin1(
                compat->color.data(), static_cast<int>(compat->color.size())));
        }

        QStringList details{index.data(GameListItemPath::FileTypeRole).toString(),
                            index.siblingAtColumn(GameListModel::COLUMN_SIZE).data().toString(),
                            index.data(GameListItemPath::VersionRole).toString()};
        details.removeAll(QString{});
        entry.details = details.join(QStringLiteral("  ·  "));
        entries.push_back(std::move(entry));
    }

    // Last played first, then favorites, then by name.
    std::ranges::stable_sort(entries, [](const Entry& a, const Entry& b) {
        const s64 time_a = Core::LaunchTimestampCache::GetLaunchTimestamp(a.program_id);
        const s64 time_b = Core::LaunchTimestampCache::GetLaunchTimestamp(b.program_id);
        if (time_a != time_b) {
            return time_a > time_b;
        }
        if (a.favorite != b.favorite) {
            return a.favorite;
        }
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });

    ApplyFilter();
    for (size_t i = 0; i < visible.size(); ++i) {
        if (entries[visible[i]].path == selected_path) {
            selected = static_cast<int>(i);
            break;
        }
    }
    slide->stop();
    position = selected;
    ScheduleBackdrop();
    UpdateOutlineTimer();
    update();
}

void HomeView::SetFilter(const QString& text) {
    if (filter == text) {
        return;
    }
    filter = text;
    ApplyFilter();
    slide->stop();
    position = 0;
    ScheduleBackdrop();
    UpdateOutlineTimer();
    update();
}

void HomeView::ApplyFilter() {
    visible.clear();
    for (size_t i = 0; i < entries.size(); ++i) {
        const QStandardItem* const item = model->itemFromIndex(entries[i].index);
        if (item != nullptr && Veshiru::FilterMatches(filter, item)) {
            visible.push_back(i);
        }
    }
    selected = 0;
    hovered_card = -1;
}

void HomeView::LoadArt(Entry& entry) {
    if (entry.art_loaded) {
        return;
    }
    entry.art_loaded = true;
    const QModelIndex index = entry.index;
    const QByteArray data = index.data(GameListItemPath::IconDataRole).toByteArray();
    if (data.isEmpty() || !entry.art.loadFromData(data)) {
        entry.art = index.data(Qt::DecorationRole).value<QPixmap>();
    }
    // Covers can be 1024 pixels wide; no card is larger than this on a 1440p screen.
    if (entry.art.width() > 640) {
        entry.art = entry.art.scaledToWidth(640, Qt::SmoothTransformation);
    }
}

const QPixmap& HomeView::ScaledArt(Entry& entry, bool large, const Metrics& m) {
    LoadArt(entry);
    QPixmap& scaled = large ? entry.large_art : entry.small_art;
    const qreal ratio = devicePixelRatioF();
    const int pixels = qRound((large ? m.card : m.small) * ratio);
    if (!entry.art.isNull() && scaled.width() != pixels) {
        scaled = entry.art.scaled(pixels, pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(ratio);
    }
    return scaled;
}

// ---- Layout ----

HomeView::Metrics HomeView::Layout() const {
    Metrics m{};
    const qreal w = width();
    const qreal h = height();
    m.scale = std::clamp(std::min(w / 1280.0, h / 620.0), 0.8, 1.5);
    m.margin = std::clamp(w * 0.045, 24.0, 110.0);
    m.gap = 20 * m.scale;
    m.tile_height = tiles.empty() ? 0 : 58 * m.scale;

    const qreal label = 44 * m.scale;
    const qreal below = tiles.empty() ? 0 : 40 * m.scale;
    const qreal foot = 54 * m.scale;
    const qreal room = h - label - below - m.tile_height - foot - 20 * m.scale;
    m.card = std::clamp(std::min(room, w * 0.29), 130.0, 460.0);
    m.info = std::clamp(m.card * 1.12, 230.0, 470.0);
    m.info = std::min(m.info, std::max(120.0, w - 2 * m.margin - m.card));
    m.small = m.card * 0.84;

    const qreal group = label + m.card + below + m.tile_height;
    const qreal top = std::max(4.0, (h - foot - group) * 0.5);
    m.card_top = top + label;
    m.tile_top = m.card_top + m.card + below;
    return m;
}

qreal HomeView::Openness(int index) const {
    return std::clamp(1.0 - std::abs(position - index), 0.0, 1.0);
}

QRectF HomeView::CardRect(int index, const Metrics& m) const {
    const qreal opened = m.card + m.info - m.small; // What opening adds to a card's width
    const qreal step = m.small + m.gap;
    const int base = static_cast<int>(std::floor(position));
    // Left edge of a card in the row, counting the part of the open cards before it.
    const auto row_left = [&](int card) {
        qreal left = card * step;
        for (const int other : {base, base + 1}) {
            if (other < card) {
                left += opened * Openness(other);
            }
        }
        return left;
    };
    const qreal part = position - base;
    const qreal current = row_left(base) * (1 - part) + row_left(base + 1) * part;
    // After the first game, a slice of the previous cover stays in view on the left.
    const qreal peek = std::min(position, 1.0) * (m.small * 0.4);
    const qreal total = VisibleCount() * step - m.gap + opened;
    const qreal scroll =
        std::clamp(current - peek, 0.0, std::max(0.0, total - (width() - 2 * m.margin)));

    const qreal open = Openness(index);
    const qreal height = m.small + (m.card - m.small) * open;
    return {m.margin + row_left(index) - scroll, m.card_top + (m.card - height) * 0.5,
            m.small + opened * open, height};
}

QRectF HomeView::ButtonRect(Button button, const QRectF& card, const Metrics& m) const {
    const qreal side = 42 * m.scale;
    const qreal play_width = 122 * m.scale;
    const qreal pad = 24 * m.scale;
    const qreal left = card.left() + card.height() + pad;
    const qreal top = card.bottom() - pad - side;
    switch (button) {
    case Button::Play:
        return {left, top, play_width, side};
    case Button::Options:
        return {left + play_width + 10 * m.scale, top, side, side};
    case Button::Favorite:
        return {left + play_width + 18 * m.scale + side, top, side, side};
    case Button::None:
    case Button::Count:
        break;
    }
    return {};
}

QRectF HomeView::TileRect(int index, const Metrics& m) const {
    const int count = static_cast<int>(tiles.size());
    if (count == 0) {
        return {};
    }
    const qreal gap = 12 * m.scale;
    const qreal room = (width() - 2 * m.margin - (count - 1) * gap) / count;
    const qreal tile_width = std::min(room, 230 * m.scale);
    return {m.margin + index * (tile_width + gap), m.tile_top, tile_width, m.tile_height};
}

QRegion HomeView::OutlineRegion() const {
    if (zone == Zone::Tiles || visible.empty()) {
        return {};
    }
    const QRect card = ToRect(CardRect(selected, Layout()));
    const int reach = OutlineReach + static_cast<int>(OutlineGap);
    return QRegion(card.adjusted(-reach, -reach, reach, reach))
        .subtracted(QRegion(card.adjusted(14, 14, -14, -14)));
}

int HomeView::CardAt(const QPointF& point) const {
    const Metrics m = Layout();
    for (int i = 0; i < VisibleCount(); ++i) {
        if (CardRect(i, m).contains(point)) {
            return i;
        }
    }
    return -1;
}

HomeView::Button HomeView::ButtonAt(const QPointF& point) const {
    if (visible.empty()) {
        return Button::None;
    }
    const Metrics m = Layout();
    const QRectF card = CardRect(selected, m);
    for (int i = 0; i < static_cast<int>(Button::Count); ++i) {
        if (ButtonRect(static_cast<Button>(i), card, m).contains(point)) {
            return static_cast<Button>(i);
        }
    }
    return Button::None;
}

int HomeView::TileAt(const QPointF& point) const {
    const Metrics m = Layout();
    for (int i = 0; i < static_cast<int>(tiles.size()); ++i) {
        if (TileRect(i, m).contains(point)) {
            return i;
        }
    }
    return -1;
}

// ---- Input ----

void HomeView::Select(int index) {
    if (visible.empty()) {
        return;
    }
    index = std::clamp(index, 0, VisibleCount() - 1);
    zone = Zone::Row;
    stepping_tile = false;
    if (index == selected) {
        UpdateOutlineTimer();
        update();
        return;
    }
    selected = index;
    for (int i = 0; i < VisibleCount(); ++i) {
        if (std::abs(i - selected) > KeptCards) {
            entries[visible[i]].small_art = {};
        }
        if (std::abs(i - selected) > 1) {
            entries[visible[i]].large_art = {};
        }
    }
    slide->stop();
    // A long jump starts next to its target instead of opening every card on the way.
    if (std::abs(position - selected) > 3) {
        position = selected + (position > selected ? 3 : -3);
    }
    slide->setStartValue(position);
    slide->setEndValue(static_cast<qreal>(selected));
    slide->start();
    ScheduleBackdrop();
    UpdateOutlineTimer();
    update();
}

void HomeView::OpenMenu() {
    if (visible.empty()) {
        return;
    }
    const Metrics m = Layout();
    const QRectF button = ButtonRect(Button::Options, CardRect(selected, m), m);
    emit MenuRequested(entries[visible[selected]].index,
                       mapToGlobal(QPointF(button.left(), button.bottom() + 6).toPoint()));
}

void HomeView::ActivateTile(int index) {
    if (index < 0 || index >= static_cast<int>(tiles.size()) || !tiles[index].activate) {
        return;
    }
    const QRect rect = ToRect(TileRect(index, Layout()));
    tiles[index].activate(QRect(mapToGlobal(rect.topLeft()), rect.size()));
    update();
}

void HomeView::HandleKey(int key) {
    // A menu or the volume slider is open: a controller moves in it as the arrow keys do.
    if (QWidget* const popup = QApplication::activePopupWidget()) {
        QWidget* const target = popup->focusWidget() != nullptr ? popup->focusWidget() : popup;
        QApplication::postEvent(target, new QKeyEvent(QEvent::KeyPress, key, Qt::NoModifier));
        QApplication::postEvent(target, new QKeyEvent(QEvent::KeyRelease, key, Qt::NoModifier));
        return;
    }
    if (header_handler && header_handler(key)) {
        return;
    }
    if (!hasFocus()) {
        setFocus(Qt::OtherFocusReason);
    }

    const bool confirm = key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space;
    if (zone == Zone::Tiles) {
        const int count = static_cast<int>(tiles.size());
        if (stepping_tile) {
            if (key == Qt::Key_Left || key == Qt::Key_Right) {
                tiles[focused_tile].step(key == Qt::Key_Left ? -1 : 1);
            } else {
                stepping_tile = false;
            }
        } else if (key == Qt::Key_Left) {
            focused_tile = std::max(0, focused_tile - 1);
        } else if (key == Qt::Key_Right) {
            focused_tile = std::min(count - 1, focused_tile + 1);
        } else if (key == Qt::Key_Up || key == Qt::Key_Escape) {
            zone = Zone::Row;
            UpdateOutlineTimer();
        } else if (confirm) {
            if (tiles[focused_tile].step) {
                stepping_tile = true;
            } else {
                ActivateTile(focused_tile);
            }
        }
        update();
        return;
    }

    switch (key) {
    case Qt::Key_Left:
        Select(selected - 1);
        break;
    case Qt::Key_Right:
        Select(selected + 1);
        break;
    case Qt::Key_PageUp:
    case Qt::Key_BracketLeft:
        Select(selected - 5);
        break;
    case Qt::Key_PageDown:
    case Qt::Key_BracketRight:
        Select(selected + 5);
        break;
    case Qt::Key_Home:
        Select(0);
        break;
    case Qt::Key_End:
        Select(VisibleCount() - 1);
        break;
    case Qt::Key_Up:
        emit HeaderRequested();
        break;
    case Qt::Key_Down:
        if (!tiles.empty()) {
            zone = Zone::Tiles;
            UpdateOutlineTimer();
            update();
        }
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (!visible.empty()) {
            emit Activated(entries[visible[selected]].index);
        }
        break;
    case Qt::Key_Menu:
    case Qt::Key_X:
        OpenMenu();
        break;
    case Qt::Key_F:
    case Qt::Key_Y:
        if (!visible.empty()) {
            emit FavoriteRequested(entries[visible[selected]].program_id);
        }
        break;
    default:
        break;
    }
}

void HomeView::keyPressEvent(QKeyEvent* event) {
    switch (event->key()) {
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Home:
    case Qt::Key_End:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
    case Qt::Key_Menu:
    case Qt::Key_F:
        if (event->modifiers() == Qt::NoModifier || event->modifiers() == Qt::KeypadModifier) {
            HandleKey(event->key());
            return;
        }
        break;
    case Qt::Key_Escape:
        if (zone == Zone::Tiles) {
            HandleKey(event->key());
            return;
        }
        break;
    default:
        break;
    }
    QWidget::keyPressEvent(event);
}

void HomeView::mousePressEvent(QMouseEvent* event) {
    setFocus(Qt::MouseFocusReason);
    const QPointF point = event->position();
    const int card = CardAt(point);
    if (event->button() == Qt::RightButton) {
        if (card >= 0) {
            Select(card);
            emit MenuRequested(entries[visible[card]].index, event->globalPosition().toPoint());
        } else {
            emit MenuRequested({}, event->globalPosition().toPoint());
        }
        return;
    }
    if (event->button() != Qt::LeftButton) {
        return;
    }
    if (const int tile = TileAt(point); tile >= 0) {
        focused_tile = tile;
        ActivateTile(tile);
        return;
    }
    pressed_button = card == selected ? ButtonAt(point) : Button::None;
    if (pressed_button == Button::None && card >= 0) {
        Select(card);
    }
    update();
}

void HomeView::mouseReleaseEvent(QMouseEvent* event) {
    const Button button = std::exchange(pressed_button, Button::None);
    update();
    if (event->button() != Qt::LeftButton || button == Button::None ||
        ButtonAt(event->position()) != button || visible.empty()) {
        return;
    }
    const Entry& entry = entries[visible[selected]];
    switch (button) {
    case Button::Play:
        emit Activated(entry.index);
        break;
    case Button::Options:
        OpenMenu();
        break;
    case Button::Favorite:
        emit FavoriteRequested(entry.program_id);
        break;
    case Button::None:
    case Button::Count:
        break;
    }
}

void HomeView::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const int card = CardAt(event->position());
    if (card < 0 || card != selected || ButtonAt(event->position()) != Button::None) {
        // Two quick clicks on a button or a setting are two clicks.
        mousePressEvent(event);
        return;
    }
    emit Activated(entries[visible[card]].index);
}

void HomeView::mouseMoveEvent(QMouseEvent* event) {
    const int card = CardAt(event->position());
    const int tile = TileAt(event->position());
    const Button button = card >= 0 && card == selected ? ButtonAt(event->position())
                                                        : Button::None;
    if (card == hovered_card && tile == hovered_tile && button == hovered_button) {
        return;
    }
    hovered_card = card;
    hovered_tile = tile;
    hovered_button = button;
    const bool clickable = tile >= 0 || button != Button::None || (card >= 0 && card != selected);
    setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void HomeView::leaveEvent(QEvent* event) {
    hovered_card = -1;
    hovered_tile = -1;
    hovered_button = Button::None;
    update();
    QWidget::leaveEvent(event);
}

void HomeView::wheelEvent(QWheelEvent* event) {
    const int delta =
        event->angleDelta().y() != 0 ? event->angleDelta().y() : event->angleDelta().x();
    event->accept();
    // A mouse wheel sends 120 a notch, a touchpad many small steps.
    wheel_delta += delta;
    const int notches = wheel_delta / 120;
    if (notches == 0) {
        return;
    }
    wheel_delta -= notches * 120;
    if (const int tile = TileAt(event->position()); tile >= 0 && tiles[tile].step) {
        tiles[tile].step(notches > 0 ? 1 : -1);
        update();
        return;
    }
    Select(selected - notches);
}

void HomeView::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    // The old backdrop stretches until the new size settles.
    ScheduleBackdrop();
}

void HomeView::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    // Play times, the last played game and the controller may have changed while a game ran.
    rebuild_timer->start();
    UpdateOutlineTimer();
}

void HomeView::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    slide->stop();
    position = selected;
    UpdateOutlineTimer();
}

void HomeView::changeEvent(QEvent* event) {
    if (event->type() == QEvent::ActivationChange || event->type() == QEvent::LanguageChange ||
        event->type() == QEvent::FontChange) {
        UpdateOutlineTimer();
        update();
    }
    QWidget::changeEvent(event);
}

void HomeView::UpdateOutlineTimer() {
    // Nothing moves behind another program's window, or while a setting has the focus.
    const bool run =
        isVisible() && isActiveWindow() && zone == Zone::Row && !visible.empty();
    if (run && !outline_timer->isActive()) {
        outline_timer->start();
    } else if (!run && outline_timer->isActive()) {
        outline_timer->stop();
        update();
    }
}

// ---- Backdrop ----

void HomeView::ScheduleBackdrop() {
    if (backdrop.isNull()) {
        backdrop_timer->start(0);
    } else {
        backdrop_timer->start(140);
    }
}

void HomeView::UpdateBackdrop() {
    if (size().isEmpty()) {
        return;
    }
    const int w = width();
    const int h = height();
    QPixmap next(w, h);
    {
        QPainter painter(&next);
        const QRect all = next.rect();
        painter.fillRect(all, QColor(0x05, 0x0c, 0x1e));

        // The cover's own colors, as a few soft patches of light behind the blue.
        if (!visible.empty()) {
            Entry& entry = entries[visible[selected]];
            LoadArt(entry);
            if (!entry.art.isNull()) {
                const QImage patches =
                    entry.art.toImage()
                        .scaled(6, 6, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                        .scaled(48, 27, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                painter.setRenderHint(QPainter::SmoothPixmapTransform);
                painter.setOpacity(0.42);
                painter.drawImage(QRect(-w / 8, -h / 5, w * 5 / 4, h * 7 / 5), patches);
                painter.setOpacity(1);
            }
        }
        painter.fillRect(all, QColor(0x0a, 0x24, 0x6e, 158));

        QLinearGradient shade(0, 0, 0, h);
        shade.setColorAt(0.0, QColor(0x07, 0x14, 0x34, 180));
        shade.setColorAt(0.22, QColor(0x07, 0x14, 0x34, 120));
        shade.setColorAt(0.55, QColor(0x05, 0x10, 0x2a, 90));
        shade.setColorAt(1.0, QColor(0x04, 0x0a, 0x18, 248));
        painter.fillRect(all, shade);

        QRadialGradient light(QPointF(w * 0.2, h * 0.42), w * 0.55);
        light.setColorAt(0.0, QColor(0x2c, 0x7c, 0xff, 84));
        light.setColorAt(1.0, QColor(0x2c, 0x7c, 0xff, 0));
        painter.fillRect(all, light);

        // The header's color at the very top, so the two read as one surface.
        QLinearGradient top(0, 0, 0, h * 0.18);
        top.setColorAt(0.0, QColor(0x07, 0x12, 0x2b, 255));
        top.setColorAt(1.0, QColor(0x07, 0x12, 0x2b, 0));
        painter.fillRect(QRectF(0, 0, w, h * 0.18), top);

        // A little grain, so the dark gradients do not show as bands.
        QImage grain(96, 96, QImage::Format_ARGB32_Premultiplied);
        u32 seed = 0x2f6b1d;
        for (int y = 0; y < grain.height(); ++y) {
            for (int x = 0; x < grain.width(); ++x) {
                seed = seed * 1664525 + 1013904223;
                const int alpha = static_cast<int>((seed >> 24) & 7);
                const int level = (seed & 0x10000) != 0 ? alpha : 0;
                grain.setPixel(x, y, qRgba(level, level, level, alpha));
            }
        }
        painter.fillRect(all, QBrush(grain));
    }

    fade->stop();
    if (backdrop.isNull() || backdrop.size() != next.size()) {
        previous_backdrop = {};
        backdrop = std::move(next);
        backdrop_fade = 1;
        update();
        return;
    }
    previous_backdrop = std::exchange(backdrop, std::move(next));
    backdrop_fade = 0;
    fade->start();
}

// ---- Painting ----

void HomeView::PaintClosedCard(QPainter& painter, Entry& entry, const QRectF& rect,
                               const Metrics& m, bool hovered) {
    const QPainterPath shape = RoundedPath(rect, ClosedCardRadius);
    const QPixmap& art = ScaledArt(entry, false, m);
    painter.save();
    painter.setClipPath(shape);
    if (art.isNull()) {
        painter.fillRect(rect, QColor(0x12, 0x2c, 0x66));
    } else {
        painter.drawPixmap(rect.topLeft(), art);
    }
    painter.fillRect(rect, QColor(0x05, 0x0e, 0x26, hovered ? 20 : 74));
    painter.restore();
    if (art.isNull()) {
        painter.setFont(Sized(font(), 16 * m.scale, QFont::DemiBold));
        painter.setPen(TextPrimary);
        painter.drawText(rect.adjusted(14, 14, -14, -14), Qt::AlignCenter | Qt::TextWordWrap,
                         entry.title);
    }
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(WithAlpha(EdgeLine, hovered ? 170 : 48), hovered ? 2 : 1));
    painter.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), ClosedCardRadius,
                            ClosedCardRadius);
}

void HomeView::PaintOpenCard(QPainter& painter, Entry& entry, const QRectF& rect, qreal openness,
                             const Metrics& m) {
    const qreal radius = ClosedCardRadius + (CardRadius - ClosedCardRadius) * openness;
    const QRectF cover(rect.left(), rect.top(), rect.height(), rect.height());

    painter.save();
    painter.setClipPath(RoundedPath(rect, radius));
    QLinearGradient surface(rect.topLeft(), rect.bottomRight());
    surface.setColorAt(0, QColor(0x17, 0x3c, 0x8c));
    surface.setColorAt(1, QColor(0x09, 0x18, 0x3e));
    painter.fillRect(rect, surface);

    const QPixmap& art = ScaledArt(entry, true, m);
    if (art.isNull()) {
        painter.fillRect(cover, QColor(0x12, 0x2c, 0x66));
        painter.setFont(Sized(font(), 18 * m.scale, QFont::DemiBold));
        painter.setPen(TextPrimary);
        painter.drawText(cover.adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap,
                         entry.title);
    } else {
        painter.drawPixmap(cover, art, QRectF(art.rect()));
    }
    if (openness < 1) {
        painter.fillRect(cover, QColor(0x05, 0x0e, 0x26, qRound(74 * (1 - openness))));
    }

    // The text comes in during the second half of the opening.
    const qreal text_opacity = std::clamp((openness - 0.45) / 0.55, 0.0, 1.0);
    if (text_opacity > 0) {
        painter.setOpacity(text_opacity);
        const qreal s = m.scale;
        const qreal pad = 24 * s;
        const qreal left = cover.right() + pad;
        const qreal text_width = std::max<qreal>(40, m.info - pad - 20 * s);
        const QRectF play = ButtonRect(Button::Play, rect, m);
        qreal y = rect.top() + 22 * s;

        if (!entry.status.isEmpty()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(entry.status_color.isValid() ? entry.status_color : AccentLight);
            const qreal dot = 9 * s;
            painter.drawEllipse(QRectF(left, y + 5 * s, dot, dot));
            painter.setFont(Sized(font(), 13 * s, QFont::Medium));
            painter.setPen(TextSecondary);
            painter.drawText(QRectF(left + dot + 8 * s, y, text_width - dot, 19 * s),
                             Qt::AlignLeft | Qt::AlignVCenter, entry.status);
            y += 26 * s;
        }

        // Two lines of small text stay under the name, whatever its length.
        const qreal line = 21 * s;
        const qreal title_room = std::max<qreal>(24 * s, play.top() - 14 * s - 2 * line - y);
        qreal title_size = std::clamp(m.card * 0.092, 18.0, 38.0);
        QRectF title_rect;
        for (;; title_size -= 2) {
            painter.setFont(Sized(font(), title_size, QFont::Bold));
            title_rect = painter.boundingRect(QRectF(left, y, text_width, 4000),
                                              Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                                              entry.title);
            if (title_rect.height() <= title_room && title_rect.width() <= text_width + 1) {
                break;
            }
            if (title_size <= 15) {
                title_rect.setHeight(std::min(title_rect.height(), title_room));
                break;
            }
        }
        painter.setPen(TextPrimary);
        painter.drawText(QRectF(left, y, text_width, title_rect.height() + 2),
                         Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, entry.title);
        y += title_rect.height() + 6 * s;

        painter.setFont(Sized(font(), 13 * s));
        painter.setPen(TextSecondary);
        QString played = tr("Not played yet");
        if (entry.play_time >= 3600) {
            played = tr("Played %1 h %2 min")
                         .arg(entry.play_time / 3600)
                         .arg(entry.play_time % 3600 / 60);
        } else if (entry.play_time > 0) {
            played = tr("Played %1 min").arg(std::max<u64>(1, entry.play_time / 60));
        }
        painter.drawText(QRectF(left, y, text_width, line), Qt::AlignLeft | Qt::AlignVCenter,
                         played);
        painter.setPen(TextMuted);
        painter.drawText(QRectF(left, y + line, text_width, line),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(entry.details, Qt::ElideRight,
                                                          static_cast<int>(text_width)));

        // Play, Options, Favorite
        const auto lit = [this](Button button) { return hovered_button == button; };
        const auto down = [this](Button button) { return pressed_button == button; };
        QLinearGradient fill(play.topLeft(), play.bottomRight());
        fill.setColorAt(0, lit(Button::Play) ? AccentLight.lighter(112) : AccentLight);
        fill.setColorAt(1, down(Button::Play) ? Accent.darker(115) : Accent);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(play, play.height() / 2, play.height() / 2);
        painter.setBrush(OnAccent);
        const QFont play_font = Sized(font(), 15 * s, QFont::Bold);
        const qreal play_text = QFontMetricsF(play_font).horizontalAdvance(tr("Play"));
        const QPointF mark(play.center().x() - (play_text + 22 * s) / 2, play.center().y());
        QPolygonF triangle;
        triangle << mark + QPointF(0, -7 * s) << mark + QPointF(0, 7 * s)
                 << mark + QPointF(12 * s, 0);
        painter.drawPolygon(triangle);
        painter.setPen(OnAccent);
        painter.setFont(play_font);
        painter.drawText(QRectF(mark.x() + 22 * s, play.top(), play_text + 2, play.height()),
                         Qt::AlignLeft | Qt::AlignVCenter, tr("Play"));

        for (const Button button : {Button::Options, Button::Favorite}) {
            const QRectF disc = ButtonRect(button, rect, m);
            painter.setPen(QPen(WithAlpha(EdgeLine, lit(button) ? 200 : 78), 1));
            painter.setBrush(QColor(0x78, 0xaa, 0xff, down(button) ? 90 : lit(button) ? 66 : 38));
            painter.drawEllipse(disc);
            if (button == Button::Options) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(0xea, 0xf3, 0xff));
                for (const int offset : {-7, 0, 7}) {
                    painter.drawEllipse(disc.center() + QPointF(offset * s, 0), 2.2 * s, 2.2 * s);
                }
            } else {
                const QColor star = entry.favorite ? AccentLight : QColor(0xea, 0xf3, 0xff);
                painter.setPen(QPen(star, 1.5 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter.setBrush(entry.favorite ? QBrush(star) : QBrush(Qt::NoBrush));
                painter.drawPolygon(StarShape(disc.center() + QPointF(0, 0.6 * s), 9 * s));
            }
        }
    }
    painter.restore();

    if (zone == Zone::Row) {
        const qreal grow = OutlineGap;
        const qreal strength = openness * (isActiveWindow() ? 1.0 : 0.5);
        const qreal turn =
            static_cast<qreal>(outline_clock.elapsed() % Veshiru::MovingOutlinePeriod) /
            Veshiru::MovingOutlinePeriod;
        Veshiru::PaintMovingOutline(painter, rect.adjusted(-grow, -grow, grow, grow),
                                    radius + grow, OutlineWidth, turn, 7.5, strength);
    } else {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(WithAlpha(EdgeLine, 90), 1.5));
        painter.drawRoundedRect(rect, radius, radius);
    }
}

void HomeView::PaintTiles(QPainter& painter, const Metrics& m) {
    const qreal s = m.scale;
    for (int i = 0; i < static_cast<int>(tiles.size()); ++i) {
        const QRectF rect = TileRect(i, m);
        const bool focused = zone == Zone::Tiles && i == focused_tile;
        const bool hovered = i == hovered_tile;
        painter.setPen(QPen(WithAlpha(EdgeLine, focused ? 255 : hovered ? 130 : 44),
                            focused ? 2 : 1));
        painter.setBrush(QColor(0x12, 0x2e, 0x74, focused || hovered ? 225 : 150));
        painter.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), 14 * s, 14 * s);

        const qreal pad = 14 * s;
        const int text_width = static_cast<int>(rect.width() - 2 * pad);
        painter.setFont(Sized(font(), 11.5 * s, QFont::Medium));
        painter.setPen(TextMuted);
        painter.drawText(QRectF(rect.left() + pad, rect.top() + 9 * s, text_width, 17 * s),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(tiles[i].caption, Qt::ElideRight,
                                                          text_width));
        QString value = tiles[i].value ? tiles[i].value() : QString{};
        if (focused && stepping_tile) {
            value = QStringLiteral("‹  %1  ›").arg(value);
        }
        painter.setFont(Sized(font(), 14 * s, QFont::DemiBold));
        painter.setPen(TextPrimary);
        painter.drawText(QRectF(rect.left() + pad, rect.top() + 28 * s, text_width, 21 * s),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(value, Qt::ElideRight, text_width));
    }
}

void HomeView::PaintFooter(QPainter& painter, const Metrics& m) {
    const qreal s = m.scale;
    const qreal line = 24 * s;
    const qreal top = height() - 20 * s - line;

    // What the buttons do, named as they are on player 1's controller, right to left.
    const Veshiru::ButtonNames names = Veshiru::DetectButtonNames();
    struct Hint {
        Veshiru::FaceButton button;
        QString key;
        QString text;
    };
    const std::array<Hint, 3> hints{{
        {Veshiru::FaceButton::East, tr("Enter"), tr("Play")},
        {Veshiru::FaceButton::North, tr("Menu"), tr("Options")},
        {Veshiru::FaceButton::West, tr("F"), tr("Favorite")},
    }};
    const QFont text_font = Sized(font(), 14 * s);
    const QFont key_font = Sized(font(), 11 * s, QFont::DemiBold);
    qreal right = width() - m.margin;
    for (const Hint& hint : hints) {
        painter.setFont(text_font);
        painter.setPen(TextSecondary);
        const qreal text_width = painter.fontMetrics().horizontalAdvance(hint.text) + 1;
        painter.drawText(QRectF(right - text_width, top, text_width, line),
                         Qt::AlignLeft | Qt::AlignVCenter, hint.text);
        right -= text_width + 8 * s;
        if (names == Veshiru::ButtonNames::Keyboard) {
            painter.setFont(key_font);
            const qreal key_width =
                std::max(line, painter.fontMetrics().horizontalAdvance(hint.key) + 14 * s);
            const QRectF cap(right - key_width, top + 1, key_width, line - 2);
            painter.setPen(QPen(WithAlpha(EdgeLine, 90), 1));
            painter.setBrush(QColor(0x78, 0xaa, 0xff, 34));
            painter.drawRoundedRect(cap, 6 * s, 6 * s);
            painter.setPen(TextPrimary);
            painter.drawText(cap, Qt::AlignCenter, hint.key);
            right -= key_width;
        } else {
            Veshiru::PaintFaceButton(painter, QRectF(right - line, top, line, line), hint.button,
                                     names);
            right -= line;
        }
        right -= 24 * s;
    }

    if (!footer.isEmpty()) {
        painter.setFont(Sized(font(), 12.5 * s));
        painter.setPen(TextMuted);
        const int room = static_cast<int>(right - m.margin);
        painter.drawText(QRectF(m.margin, top, room, line), Qt::AlignLeft | Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(footer, Qt::ElideRight, room));
    }
}

void HomeView::paintEvent(QPaintEvent* event) {
    QPainter painter(this);
    const QRect dirty = event->rect();
    if (backdrop.isNull()) {
        painter.fillRect(dirty, QColor(0x07, 0x12, 0x2b));
    } else if (backdrop.size() != size()) {
        painter.drawPixmap(rect(), backdrop);
    } else {
        if (backdrop_fade < 1 && !previous_backdrop.isNull()) {
            painter.drawPixmap(dirty, previous_backdrop, dirty);
            painter.setOpacity(backdrop_fade);
        }
        painter.drawPixmap(dirty, backdrop, dirty);
        painter.setOpacity(1);
    }

    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setRenderHint(QPainter::TextAntialiasing);

    const Metrics m = Layout();
    const auto touches = [event](const QRectF& rect) {
        return event->region().intersects(rect.toAlignedRect());
    };

    const QRectF label(m.margin, m.card_top - 42 * m.scale, width() - 2 * m.margin, 24 * m.scale);
    if (touches(label)) {
        QString heading = tr("Your games");
        if (!filter.isEmpty()) {
            heading = tr("Search results");
        } else if (!visible.empty() && Core::LaunchTimestampCache::GetLaunchTimestamp(
                                           entries[visible.front()].program_id) > 0) {
            heading = tr("Jump back in");
        }
        painter.setFont(Sized(font(), 14 * m.scale, QFont::DemiBold));
        painter.setPen(QColor(0x9c, 0xc8, 0xff));
        painter.drawText(label, Qt::AlignLeft | Qt::AlignVCenter, heading);
        painter.setFont(Sized(font(), 13 * m.scale));
        painter.setPen(TextMuted);
        painter.drawText(label, Qt::AlignRight | Qt::AlignVCenter,
                         visible.empty() ? QString{}
                                         : tr("%1 of %2").arg(selected + 1).arg(VisibleCount()));
    }

    if (visible.empty()) {
        painter.setFont(Sized(font(), 20 * m.scale, QFont::DemiBold));
        painter.setPen(TextPrimary);
        painter.drawText(QRectF(m.margin, m.card_top, width() - 2 * m.margin, m.card),
                         Qt::AlignCenter | Qt::TextWordWrap,
                         filter.isEmpty() ? tr("Looking for your games...")
                                          : tr("No games match \"%1\"").arg(filter));
    }
    // Closed cards first, so the open one's outline is over its neighbours.
    std::vector<int> open;
    for (int i = 0; i < VisibleCount(); ++i) {
        const QRectF rect = CardRect(i, m);
        if (rect.right() < -OutlineReach || rect.left() > width() + OutlineReach) {
            continue;
        }
        if (Openness(i) > 0) {
            open.push_back(i);
        } else if (touches(rect)) {
            PaintClosedCard(painter, entries[visible[i]], rect, m, i == hovered_card);
        }
    }
    for (const int i : open) {
        PaintOpenCard(painter, entries[visible[i]], CardRect(i, m), Openness(i), m);
    }

    if (!tiles.empty() && touches(QRectF(0, m.tile_top, width(), m.tile_height))) {
        PaintTiles(painter, m);
    }
    if (touches(QRectF(0, height() - 60 * m.scale, width(), 60 * m.scale))) {
        PaintFooter(painter, m);
    }
}
