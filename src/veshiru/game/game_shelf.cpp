// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QAbstractItemView>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QWheelEvent>
#include <QItemSelectionModel>

#include "qt_common/config/uisettings.h"
#include "qt_common/game_list/model.h"
#include "veshiru/game/common.h"
#include "veshiru/game/game_shelf.h"
#include "veshiru/game/game_shelf_delegate.h"

namespace {
// Visual constants for the shelf overlay
constexpr int BASE_SPACING = 40;
constexpr int ACTION_BAR_H = 54;
} // namespace

GameShelf::GameShelf(QWidget* parent) : QListView{parent} {
    m_delegate = new GameShelfDelegate(this);
    setItemDelegate(m_delegate);

    setViewMode(QListView::IconMode);
    setMovement(QListView::Static);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setSelectionBehavior(QAbstractItemView::SelectItems);

    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::StrongFocus);

    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setContextMenuPolicy(Qt::CustomContextMenu);

    setFlow(QListView::LeftToRight);
    setWrapping(false);
    setSpacing(0);
    setWordWrap(false);
    setTextElideMode(Qt::ElideNone);

    setStyleSheet(QStringLiteral("QListView { background: transparent; border: none; }"));
    setFrameShape(QFrame::NoFrame);
    setViewportMargins(0, 48, 0, ACTION_BAR_H);

    UpdateIconSize();
}

void GameShelf::SetModel(GameListModel* model) {
    QListView::setModel(model);
    UpdateIconSize();
}

void GameShelf::ApplyFilter(const QString& edit_filter_text, GameListModel* model) {
    const int row_count = model->rowCount();
    for (int i = 0; i < row_count; ++i) {
        QStandardItem* item = model->item(i, 0);
        if (!item)
            continue;
        setRowHidden(i, !Veshiru::FilterMatches(edit_filter_text, item));
    }
}

void GameShelf::UpdateIconSize() {
    const u32 icon_size = UISettings::values.game_cover_size.GetValue();
    int cover_h = static_cast<int>(icon_size);
    if (cover_h == 0)
        cover_h = 192;
    cover_h = qBound(120, cover_h, 384);

    const int cover_w = cover_h * 3 / 4;
    m_delegate->setCoverSize(cover_h);

    // Reserve spacing between covers plus vertical room for the title and action bar
    const int item_w = cover_w + BASE_SPACING;
    const int item_h = cover_h + 16;
    setGridSize(QSize(item_w, item_h));
}

void GameShelf::wheelEvent(QWheelEvent* event) {
    QScrollBar* bar = horizontalScrollBar();
    if (bar->maximum() == 0) {
        QListView::wheelEvent(event);
        return;
    }
    const QPoint delta = event->pixelDelta().isNull() ? event->angleDelta() : event->pixelDelta();
    const int amount = delta.y() != 0 ? delta.y() : delta.x();
    if (amount == 0) {
        QListView::wheelEvent(event);
        return;
    }
    bar->setValue(bar->value() - amount);
    event->accept();
}

void GameShelf::resizeEvent(QResizeEvent* event) {
    QListView::resizeEvent(event);
    UpdateIconSize();
    viewport()->update();
}

void GameShelf::keyPressEvent(QKeyEvent* event) {
    switch (event->key()) {
    case Qt::Key_Right:
    case Qt::Key_D: {
        const QModelIndex current = currentIndex();
        if (current.isValid()) {
            int next_row = current.row() + 1;
            while (next_row < model()->rowCount() && isRowHidden(next_row))
                ++next_row;
            if (next_row < model()->rowCount()) {
                setCurrentIndex(model()->index(next_row, 0));
                ScrollToSelected();
            }
        }
        event->accept();
        return;
    }
    case Qt::Key_Left:
    case Qt::Key_A: {
        const QModelIndex current = currentIndex();
        if (current.isValid()) {
            int prev_row = current.row() - 1;
            while (prev_row >= 0 && isRowHidden(prev_row))
                --prev_row;
            if (prev_row >= 0) {
                setCurrentIndex(model()->index(prev_row, 0));
                ScrollToSelected();
            }
        }
        event->accept();
        return;
    }
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space: {
        const QModelIndex current = currentIndex();
        if (current.isValid()) {
            emit activated(current);
            emit GameActivated(current);
        }
        event->accept();
        return;
    }
    default:
        break;
    }
    QListView::keyPressEvent(event);
}

void GameShelf::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::RightButton) {
        emit customContextMenuRequested(event->pos());
        event->accept();
        return;
    }
    QListView::mousePressEvent(event);
}

void GameShelf::mouseDoubleClickEvent(QMouseEvent* event) {
    QModelIndex idx = indexAt(event->pos());
    if (idx.isValid()) {
        emit activated(idx);
        emit GameActivated(idx);
        event->accept();
        return;
    }
    QListView::mouseDoubleClickEvent(event);
}

void GameShelf::selectionChanged(const QItemSelection& selected,
                                 const QItemSelection& deselected) {
    QListView::selectionChanged(selected, deselected);
    // Keep the selected item centered
    if (!selected.indexes().isEmpty()) {
        ScrollToSelected();
    }
    viewport()->update();
}

void GameShelf::ScrollToSelected() {
    const QModelIndex current = currentIndex();
    if (!current.isValid())
        return;
    const QRect v_rect = viewport()->rect();
    const QRect item_rect = visualRect(current);
    if (!item_rect.isValid())
        return;

    const int center_x = v_rect.center().x();
    const int item_center = item_rect.center().x();
    const int diff = item_center - center_x;

    QScrollBar* bar = horizontalScrollBar();
    bar->setValue(bar->value() + diff);
}

QModelIndex GameShelf::indexAt(const QPoint& point) const {
    QModelIndex index = QListView::indexAt(point);
    if (!index.isValid())
        return {};
    return index;
}

void GameShelf::paintEvent(QPaintEvent* event) {
    // Paint the deep-navy background first, then let QListView draw the delegates, then
    // overlay the shelf surface, action bar and title on top.
    QPainter bg(viewport());
    bg.fillRect(viewport()->rect(), QColor(10, 21, 38));
    bg.end();

    QListView::paintEvent(event);

    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRect v_rect = viewport()->rect();
    // Fade at the edges to hint at off-screen cases
    QLinearGradient left_fade(0, 0, v_rect.width() / 6, 0);
    left_fade.setColorAt(0, QColor(10, 21, 38, 200));
    left_fade.setColorAt(1, QColor(10, 21, 38, 0));
    painter.fillRect(QRect(0, 50, v_rect.width() / 6, v_rect.height() - ACTION_BAR_H - 70),
                     left_fade);
    QLinearGradient right_fade(v_rect.right() - v_rect.width() / 6, 0, v_rect.right(), 0);
    right_fade.setColorAt(0, QColor(10, 21, 38, 0));
    right_fade.setColorAt(1, QColor(10, 21, 38, 200));
    painter.fillRect(QRect(v_rect.right() - v_rect.width() / 6, 50, v_rect.width() / 6,
                           v_rect.height() - ACTION_BAR_H - 70),
                     right_fade);

    const int shelf_y = v_rect.bottom() - ACTION_BAR_H - 10;

    // Shelf surface (subtle dark band with top highlight)
    QLinearGradient shelf_grad(0, shelf_y - 2, 0, shelf_y + 12);
    shelf_grad.setColorAt(0, QColor(23, 57, 92, 200));
    shelf_grad.setColorAt(0.3, QColor(14, 33, 64, 240));
    shelf_grad.setColorAt(1, QColor(10, 21, 38, 255));
    painter.fillRect(QRect(0, shelf_y, v_rect.width(), v_rect.bottom() - shelf_y - ACTION_BAR_H),
                     shelf_grad);

    // Shelf edge highlight
    painter.setPen(QPen(QColor(79, 168, 255, 90), 1));
    painter.drawLine(0, shelf_y, v_rect.width(), shelf_y);

    // Action bar background
    QRect bar_rect(0, v_rect.bottom() - ACTION_BAR_H, v_rect.width(), ACTION_BAR_H);
    QLinearGradient bar_grad(0, bar_rect.top(), 0, bar_rect.bottom());
    bar_grad.setColorAt(0, QColor(10, 21, 38, 240));
    bar_grad.setColorAt(1, QColor(7, 15, 28, 255));
    painter.fillRect(bar_rect, bar_grad);
    painter.setPen(QPen(QColor(26, 51, 85), 1));
    painter.drawLine(0, bar_rect.top(), v_rect.width(), bar_rect.top());

    // Action buttons (drawn as text, matching nx2-flow layout)
    QFont btn_font = font();
    btn_font.setPixelSize(12);
    btn_font.setBold(true);
    painter.setFont(btn_font);

    const int btn_y = bar_rect.center().y() + 5;
    const int btn_pad = 24;
    int x = btn_pad;

    auto drawButton = [&](const QString& key, const QString& label, const QColor& key_color,
                          bool primary = false) {
        // Key cap
        QFontMetrics fm(btn_font);
        const int key_w = fm.horizontalAdvance(key) + 12;
        const int key_h = 22;
        QRect key_rect(x, btn_y - key_h / 2, key_w, key_h);
        painter.setPen(Qt::NoPen);
        if (primary) {
            painter.setBrush(QColor(0, 210, 120));
        } else {
            painter.setBrush(QColor(39, 76, 116));
        }
        painter.drawRoundedRect(key_rect, 11, 11);
        painter.setPen(primary ? QColor(6, 18, 31) : QColor(237, 246, 255));
        painter.drawText(key_rect, Qt::AlignCenter, key);

        // Label
        x += key_w + 8;
        painter.setPen(QColor(179, 200, 222));
        painter.drawText(x, btn_y + 4, label);
        x += fm.horizontalAdvance(label) + btn_pad * 2;
    };

    // Left: settings gear (text icon)
    painter.setPen(QColor(125, 151, 179));
    QFont icon_font = btn_font;
    icon_font.setPixelSize(16);
    painter.setFont(icon_font);
    painter.drawText(btn_pad, btn_y + 5, QStringLiteral("\u2699"));
    x = btn_pad + 28;

    // Wi-Fi / connectivity indicator
    painter.drawText(x, btn_y + 5, QStringLiteral("\u25CF"));
    x += 28;

    // Center buttons
    int center_start = v_rect.center().x() - 260;
    x = qMax(x + btn_pad, center_start);
    painter.setFont(btn_font);

    drawButton(QStringLiteral("A"), tr("Play"), QColor(0, 210, 120), true);
    drawButton(QStringLiteral("X"), tr("Flip"), QColor(39, 76, 116));
    drawButton(QStringLiteral("Y"), tr("Options"), QColor(39, 76, 116));
    drawButton(QStringLiteral("L/R"), tr("Shelf"), QColor(39, 76, 116));

    // Right: page counter
    const QModelIndex current = currentIndex();
    if (current.isValid() && model()) {
        // Count visible games
        int total = 0;
        for (int r = 0; r < model()->rowCount(); ++r) {
            if (!isRowHidden(r))
                ++total;
        }
        int pos = 0;
        for (int r = 0; r < current.row(); ++r) {
            if (!isRowHidden(r))
                ++pos;
        }
        painter.setPen(QColor(125, 151, 179));
        painter.drawText(v_rect.right() - btn_pad - 60, btn_y + 4,
                         QStringLiteral("%1 of %2").arg(pos + 1).arg(total));
    }

    // Power button (far right)
    painter.setFont(icon_font);
    painter.setPen(QColor(125, 151, 179));
    painter.drawText(v_rect.right() - btn_pad - 10, btn_y + 5,
                     QStringLiteral("\u23FB"));

    // Title "nx2-flow" at top center
    QFont title_font = font();
    title_font.setPixelSize(28);
    title_font.setBold(true);
    painter.setFont(title_font);
    painter.setPen(QColor(237, 246, 255, 230));
    painter.drawText(v_rect.adjusted(0, 10, 0, 0), Qt::AlignHCenter | Qt::AlignTop,
                     QStringLiteral("nx2-flow"));
}
