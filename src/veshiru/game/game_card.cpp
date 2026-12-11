// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QPainter>
#include <QPainterPath>
#include "game_card.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/game_list/game_list_p.h"

GameCard::GameCard(QObject* parent) : QStyledItemDelegate{parent} {
    setObjectName("GameCard");
}

void GameCard::paint(QPainter* painter, const QStyleOptionViewItem& option,
                     const QModelIndex& index) const {
    if (!index.isValid())
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    constexpr int cardCornerRadius = 14;

    const QRect cardRect = getCardRect(option, index);

    QPalette palette = option.palette;
    const bool veshiru_theme = UISettings::values.theme == "veshiru";
    QColor backgroundColor =
        veshiru_theme ? QColor(0x0c, 0x17, 0x29) : palette.alternateBase().color();
    QColor borderColor = veshiru_theme ? QColor(0x18, 0x2a, 0x44) : palette.mid().color();
    QColor textColor = veshiru_theme ? QColor(0xf1, 0xf6, 0xfd) : palette.text().color();
    qreal borderWidth = 1.0;

    // highlight on select or hover
    if (option.state & QStyle::State_Selected) {
        backgroundColor = veshiru_theme ? QColor(0x1b, 0x34, 0x59)
                                        : palette.highlight().color().darker(140);
        borderColor = veshiru_theme ? QColor(0x3d, 0x8d, 0xff) : palette.highlight().color();
        textColor = Qt::white;
        borderWidth = 2.0;
    } else if (option.state & QStyle::State_MouseOver) {
        backgroundColor =
            veshiru_theme ? QColor(0x14, 0x23, 0x38) : backgroundColor.lighter(115);
        borderColor = veshiru_theme ? QColor(0x2e, 0x4c, 0x75) : borderColor.lighter(130);
    }

    const QRectF card_f = QRectF(cardRect).adjusted(0.5, 0.5, -0.5, -0.5);
    const bool selected = option.state & QStyle::State_Selected;
    if (veshiru_theme && selected) {
        // The same glow as the HOME Menu's selection ring, still here because list views do
        // not animate: a soft halo and a royal-to-sky blue outline from the app icon.
        QColor halo(92, 216, 255);
        for (int pass = 3; pass >= 1; --pass) {
            halo.setAlpha(18);
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(halo, 2.0 + pass * 2.5));
            painter->drawRoundedRect(card_f, cardCornerRadius, cardCornerRadius);
        }
        QLinearGradient outline(card_f.topLeft(), card_f.bottomRight());
        outline.setColorAt(0.0, QColor(108, 196, 255));
        outline.setColorAt(0.5, QColor(61, 141, 255));
        outline.setColorAt(1.0, QColor(150, 236, 255));
        painter->setBrush(backgroundColor);
        painter->setPen(QPen(QBrush(outline), 2.0));
    } else {
        painter->setBrush(backgroundColor);
        painter->setPen(QPen(borderColor, borderWidth));
    }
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
            painter->setBrush(QColor(0x08, 0x0f, 0x1c, 200));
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
        // carousel mode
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
