// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>

#include <QPainter>
#include <QPainterPath>
#include "game_card.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/game_list/game_list_p.h"
#include "veshiru/game/moving_outline.h"

GameCard::GameCard(QObject* parent) : QStyledItemDelegate{parent} {
    setObjectName("GameCard");
    m_clock.start();
}

void GameCard::paint(QPainter* painter, const QStyleOptionViewItem& option,
                     const QModelIndex& index) const {
    if (!index.isValid())
        return;
    if (UISettings::values.theme == "veshiru") {
        paintVeshiru(painter, option, index);
        return;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    constexpr int cardCornerRadius = 14;

    const QRect cardRect = getCardRect(option, index);

    QPalette palette = option.palette;
    QColor backgroundColor = palette.alternateBase().color();
    QColor borderColor = palette.mid().color();
    QColor textColor = palette.text().color();
    qreal borderWidth = 1.0;

    // highlight on select or hover
    if (option.state & QStyle::State_Selected) {
        backgroundColor = palette.highlight().color().darker(140);
        borderColor = palette.highlight().color();
        textColor = Qt::white;
        borderWidth = 2.0;
    } else if (option.state & QStyle::State_MouseOver) {
        backgroundColor = backgroundColor.lighter(115);
        borderColor = borderColor.lighter(130);
    }

    const QRectF card_f = QRectF(cardRect).adjusted(0.5, 0.5, -0.5, -0.5);
    painter->setBrush(backgroundColor);
    painter->setPen(QPen(borderColor, borderWidth));
    painter->drawRoundedRect(card_f, cardCornerRadius, cardCornerRadius);

    const u32 icon_size = UISettings::values.game_cover_size.GetValue();
    QPixmap icon_pixmap = index.data(Qt::DecorationRole).value<QPixmap>();

    QRect iconRect;
    if (!icon_pixmap.isNull()) {
        QSize scaled = icon_pixmap.size();
        scaled.scale(icon_size, icon_size, Qt::KeepAspectRatio);

        iconRect = {cardRect.left() + (cardRect.width() - scaled.width()) / 2,
                    cardRect.top() + cardMargin - 1, scaled.width(), scaled.height()};

        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

        painter->save();
        QPainterPath clip_path;
        clip_path.addRoundedRect(iconRect, cardCornerRadius, cardCornerRadius);
        painter->setClipPath(clip_path);
        painter->drawPixmap(iconRect, icon_pixmap);
        painter->restore();

        const u64 program_id = index.data(GameListItemPath::ProgramIdRole).toULongLong();
        if (program_id != 0 && UISettings::values.favorited_ids.contains(program_id)) {
            const QRect badge(iconRect.right() - 22, iconRect.top() + 6, 16, 16);
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0x08, 0x13, 0x2d, 200));
            painter->drawEllipse(badge.adjusted(-2, -2, 2, 2));
            painter->drawPixmap(badge,
                                QPixmap(QStringLiteral(":/veshiru/icons/star_accent@2x.png")));
        }
    } else {
        iconRect = {cardRect.left() + cardMargin, cardRect.top() + cardMargin,
                    static_cast<int>(icon_size), static_cast<int>(icon_size)};
    }

    if (UISettings::values.show_game_name.GetValue()) {
        QRect textRect = cardRect;
        textRect.setTop(iconRect.bottom() + cardMargin);
        textRect.adjust(cardMargin, 0, -cardMargin, -cardMargin);

        QString title = index.data(Qt::DisplayRole).toString().split(QLatin1Char('\n')).first();

        painter->setPen(textColor);
        QFont font = option.font;
        font.setBold(true);
        font.setPixelSize(std::max(11.0, std::sqrt(static_cast<double>(icon_size))));
        painter->setFont(font);

        painter->drawText(textRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, title);
    }

    painter->restore();
}

void GameCard::paintVeshiru(QPainter* painter, const QStyleOptionViewItem& option,
                            const QModelIndex& index) const {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);

    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered = option.state & QStyle::State_MouseOver;
    // Room around the card for the outline
    const QRectF card = QRectF(getCardRect(option, index)).adjusted(4, 4, -4, -4);
    constexpr qreal inset = 8;
    constexpr qreal radius = 24;

    if (selected || hovered) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(selected ? QColor(0x15, 0x37, 0x82) : QColor(0x0f, 0x22, 0x50));
        painter->drawRoundedRect(card, radius, radius);
    }

    const bool show_name = UISettings::values.show_game_name.GetValue();
    const qreal icon_size = UISettings::values.game_cover_size.GetValue();
    const QPixmap pixmap = index.data(Qt::DecorationRole).value<QPixmap>();
    qreal text_top = card.top() + inset;
    if (icon_size > 0 && !pixmap.isNull()) {
        const qreal side = std::min(card.width() - 2 * inset, icon_size);
        const QRectF cover(card.left() + (card.width() - side) / 2, card.top() + inset, side, side);
        const qreal cover_radius = side * 0.18; // As RoundedIcon rounds the picture itself
        QPainterPath clip;
        clip.addRoundedRect(cover, cover_radius, cover_radius);
        painter->save();
        painter->setClipPath(clip);
        painter->fillRect(cover, QColor(0x0f, 0x22, 0x50));
        QSizeF scaled = pixmap.deviceIndependentSize();
        scaled.scale(cover.size(), Qt::KeepAspectRatio);
        QRectF target(QPointF(0, 0), scaled);
        target.moveCenter(cover.center());
        painter->drawPixmap(target, pixmap, QRectF(pixmap.rect()));
        painter->restore();
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(QColor(0x96, 0xc3, 0xff, 50), 1));
        painter->drawRoundedRect(cover.adjusted(0.5, 0.5, -0.5, -0.5), cover_radius,
                                 cover_radius);

        const u64 program_id = index.data(GameListItemPath::ProgramIdRole).toULongLong();
        if (program_id != 0 && UISettings::values.favorited_ids.contains(program_id)) {
            const QRectF badge(cover.right() - 30, cover.top() + 8, 22, 22);
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0x06, 0x10, 0x28, 210));
            painter->drawEllipse(badge);
            painter->drawPixmap(badge.adjusted(3, 3, -3, -3).toRect(),
                                QPixmap(QStringLiteral(":/veshiru/icons/star_accent@2x.png")));
        }
        text_top = cover.bottom() + 8;
    }

    if (show_name || icon_size == 0) {
        const QRectF text(card.left() + inset + 2, text_top, card.width() - 2 * inset - 4,
                          card.bottom() - text_top - 4);
        QFont font = option.font;
        font.setPixelSize(std::clamp(static_cast<int>(icon_size * 0.085), 12, 17));
        font.setWeight(QFont::DemiBold);
        painter->setFont(font);
        painter->setPen(selected ? QColor(0xff, 0xff, 0xff) : QColor(0xdc, 0xe8, 0xfa));
        const QString title =
            index.data(Qt::DisplayRole).toString().section(QLatin1Char('\n'), 0, 0);
        const QFontMetrics metrics(font);
        const int lines = std::max(1, static_cast<int>(text.height()) / metrics.lineSpacing());
        // Wrapped text has no elision of its own: shorten a name that needs more lines than fit.
        QString shown = title;
        const auto fits = [&](const QString& candidate) {
            return metrics
                       .boundingRect(QRect(0, 0, static_cast<int>(text.width()), 10000),
                                     Qt::AlignLeft | Qt::TextWordWrap, candidate)
                       .height() <= lines * metrics.lineSpacing() + 1;
        };
        while (!fits(shown) && shown.size() > 4) {
            shown = shown.left(shown.size() - 4).trimmed() + QStringLiteral("…");
        }
        painter->drawText(text, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, shown);
    }

    if (selected) {
        const qreal turn = static_cast<qreal>(m_clock.elapsed() % Veshiru::MovingOutlinePeriod) /
                           Veshiru::MovingOutlinePeriod;
        Veshiru::PaintMovingOutline(*painter, card.adjusted(1, 1, -1, -1), radius, 3, turn, 3);
    }
    painter->restore();
}

QRect GameCard::getCardRect(const QStyleOptionViewItem& option, const QModelIndex& index) const {
    const int cell_width = option.rect.width();

    const int card_width = cell_width - m_padding;

    int card_left, card_top, card_height;

    if (m_columns >= 1) {
        // grid mode

        // center everything in-line, such that the leftmost and rightmost cards
        // have ~ equal padding to the edge of the viewport
        // spacing between each card is larger, but equal to each other
        const int column = index.row() % m_columns;

        const int row_width = m_columns * cell_width;
        const int total_gap = row_width - cardMargin * 2 - m_columns * card_width;
        const int gap = (m_columns > 1) ? (total_gap / (m_columns - 1)) : 0;
        card_left =
            option.rect.left() - column * cell_width + cardMargin + column * (card_width + gap) + 4;

        // fill cell vertically
        card_top = option.rect.top() + cardMargin;
        card_height = option.rect.height() - cardMargin - 1;
    } else {
        // one row
        card_left = option.rect.left() + cardMargin + 4;

        // the delegate itself takes up the full height, but the card itself
        // gets centered
        const int content_height = m_contentSize.height() - cardMargin;
        const int cell_height = option.rect.height();

        card_height = std::min(content_height, cell_height - cardMargin * 2) - 1;
        card_top = option.rect.top() + (cell_height - card_height) / 2;
    }

    return QRect(card_left, card_top, card_width - cardMargin, card_height);
}

bool GameCard::hitTest(const QPoint& point, const QModelIndex& index, const QWidget* widget,
                       const QRect& cellRect) const {
    QStyleOptionViewItem option;
    option.initFrom(widget);
    option.rect = cellRect;
    return getCardRect(option, index).contains(point);
}

QSize GameCard::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
    return m_size;
}

void GameCard::setSize(const QSize& newSize, const QSize& contentSize, const int padding,
                       const int columns) {
    m_size = newSize;
    m_contentSize = contentSize;
    m_padding = padding;
    m_columns = columns;
}
