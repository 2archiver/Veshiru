// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QStyledItemDelegate>

/**
 * Paints game cases for the Shelf View with a 3D box effect:
 * a spine, front cover with rounded corners, and subtle drop shadow.
 * Cases are painted at the rect the view gives them; the view handles
 * positioning, scaling and the shelf/reflection.
 */
class GameShelfDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit GameShelfDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;

    /// Whether a point inside the visual rect hits the painted case.
    bool hitTest(const QPoint& point, const QRect& caseRect) const;

    void setCoverSize(int size);
    int coverSize() const { return m_cover_size; }

private:
    int m_cover_size = 200;
};
