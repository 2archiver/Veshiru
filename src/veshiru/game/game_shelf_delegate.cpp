// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include "game_shelf_delegate.h"

GameShelfDelegate::GameShelfDelegate(QObject* parent) : QStyledItemDelegate{parent} {
    setObjectName("GameShelfDelegate");
}

void GameShelfDelegate::setCoverSize(int size) {
    m_cover_size = qBound(80, size, 480);
}

void GameShelfDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                              const QModelIndex& index) const {
    if (!index.isValid())
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRect rect = option.rect;
    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered = option.state & QStyle::State_MouseOver;

    // Case dimensions
    const int case_width = rect.width();
    const int case_height = rect.height();
    if (case_width < 10 || case_height < 10) {
        painter->restore();
        return;
    }

    const int spine_width = qMax(6, case_width / 22);
    const int corner_radius = qMax(4, case_width / 32);

    // Drop shadow
    if (selected) {
        painter->setPen(Qt::NoPen);
        QColor glow(79, 168, 255, 90);
        for (int i = 12; i > 0; --i) {
            glow.setAlpha(120 - i * 9);
            painter->setBrush(glow);
            painter->drawRoundedRect(rect.adjusted(-i, -i, i, i), corner_radius + i / 2,
                                     corner_radius + i / 2);
        }
    } else {
        painter->setPen(Qt::NoPen);
        QColor shadow(0, 0, 0, hovered ? 100 : 70);
        painter->setBrush(shadow);
        painter->drawRoundedRect(rect.adjusted(2, 4, 2, 4), corner_radius, corner_radius);
    }

    // Spine (left edge, slightly darker)
    QRect spineRect(rect.left(), rect.top(), spine_width, case_height);
    painter->setPen(Qt::NoPen);
    painter->setBrush(selected ? QColor(42, 111, 192) : QColor(20, 40, 65));
    {
        QPainterPath spine_path;
        spine_path.moveTo(spineRect.left() + corner_radius, spineRect.top());
        spine_path.lineTo(spineRect.right(), spineRect.top());
        spine_path.lineTo(spineRect.right(), spineRect.bottom());
        spine_path.lineTo(spineRect.left() + corner_radius, spineRect.bottom());
        spine_path.quadTo(spineRect.left(), spineRect.bottom(), spineRect.left(),
                         spineRect.bottom() - corner_radius);
        spine_path.lineTo(spineRect.left(), spineRect.top() + corner_radius);
        spine_path.quadTo(spineRect.left(), spineRect.top(), spineRect.left() + corner_radius,
                         spineRect.top());
        painter->drawPath(spine_path);
    }

    // Front face
    QRect frontRect = rect.adjusted(spine_width - 2, 1, -1, -1);
    if (frontRect.width() <= 0 || frontRect.height() <= 0) {
        painter->restore();
        return;
    }

    // Cover art (or dark placeholder)
    QPixmap icon_pixmap = index.data(Qt::DecorationRole).value<QPixmap>();

    QPainterPath front_path;
    front_path.addRoundedRect(frontRect, corner_radius - 1, corner_radius - 1);
    painter->setClipPath(front_path);

    if (!icon_pixmap.isNull()) {
        QSize scaled = icon_pixmap.size();
        scaled.scale(frontRect.size(), Qt::KeepAspectRatioByExpanding);
        QRect drawRect(frontRect.left() + (frontRect.width() - scaled.width()) / 2,
                       frontRect.top() + (frontRect.height() - scaled.height()) / 2,
                       scaled.width(), scaled.height());
        painter->drawPixmap(drawRect, icon_pixmap);
    } else {
        // Default case: deep navy gradient
        QLinearGradient grad(frontRect.topLeft(), frontRect.bottomRight());
        grad.setColorAt(0, QColor(20, 49, 79));
        grad.setColorAt(1, QColor(10, 21, 38));
        painter->fillRect(frontRect, grad);
    }

    // Title bar on the front for readability when no cover
    if (icon_pixmap.isNull()) {
        QRect title_bar(frontRect.left(), frontRect.bottom() - frontRect.height() / 4,
                       frontRect.width(), frontRect.height() / 4);
        painter->fillRect(title_bar, QColor(79, 168, 255, 180));
        QString title = index.data(Qt::DisplayRole).toString().split(QLatin1Char('\n')).first();
        painter->setPen(QColor(255, 255, 255));
        QFont f = option.font;
        f.setBold(true);
        f.setPixelSize(qMax(9, frontRect.width() / 14));
        painter->setFont(f);
        QFontMetrics fm(f);
        painter->drawText(title_bar.adjusted(8, 0, -8, 0), Qt::AlignLeft | Qt::AlignVCenter,
                         fm.elidedText(title, Qt::ElideRight, title_bar.width() - 16));
    }

    painter->setClipping(false);

    // Edge highlight
    painter->setPen(QPen(selected ? QColor(116, 203, 255) : QColor(39, 76, 116), 1));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(frontRect, corner_radius - 1, corner_radius - 1);

    // Spine line
    painter->setPen(QPen(QColor(10, 21, 38), 1));
    painter->drawLine(QPoint(rect.left() + spine_width, rect.top() + corner_radius),
                      QPoint(rect.left() + spine_width, rect.bottom() - corner_radius));

    painter->restore();
}

QSize GameShelfDelegate::sizeHint(const QStyleOptionViewItem& option,
                                  const QModelIndex& index) const {
    // Size is controlled by the view's layout; return a reasonable default
    return QSize(m_cover_size * 3 / 4, m_cover_size);
}

bool GameShelfDelegate::hitTest(const QPoint& point, const QRect& caseRect) const {
    return caseRect.contains(point);
}
