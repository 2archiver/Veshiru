// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <utility>

#include <QBrush>
#include <QConicalGradient>
#include <QPainter>
#include <QPen>
#include <QRectF>

namespace Veshiru {

/// Milliseconds for the outline's light to go around once.
constexpr qint64 MovingOutlinePeriod = 3600;

/// The outline of the selected game in the library: deep blue all the way around, with a bright
/// crest that travels along it, over a soft glow. `turn` is how far around the crest is, from 0
/// to 1, and `glow` how far the glow reaches past the stroke.
inline void PaintMovingOutline(QPainter& painter, const QRectF& rect, qreal radius, qreal width,
                               qreal turn, qreal glow, qreal strength = 1) {
    if (strength <= 0) {
        return;
    }
    QConicalGradient light(rect.center(), -360.0 * turn);
    light.setColorAt(0.00, QColor(0xff, 0xff, 0xff));
    light.setColorAt(0.05, QColor(0x9b, 0xe9, 0xff));
    light.setColorAt(0.16, QColor(0x38, 0xb6, 0xff));
    light.setColorAt(0.34, QColor(0x25, 0x63, 0xff));
    light.setColorAt(0.50, QColor(0x1b, 0x3f, 0xd6));
    light.setColorAt(0.62, QColor(0x25, 0x63, 0xff));
    light.setColorAt(0.80, QColor(0x25, 0xc9, 0xff));
    light.setColorAt(0.95, QColor(0xc9, 0xf6, 0xff));
    light.setColorAt(1.00, QColor(0xff, 0xff, 0xff));

    painter.save();
    painter.setOpacity(painter.opacity() * strength);
    painter.setBrush(Qt::NoBrush);
    constexpr std::array<std::pair<double, int>, 3> layers{{{2.0, 16}, {1.33, 26}, {0.67, 40}}};
    for (const auto& [reach, alpha] : layers) {
        painter.setPen(QPen(QColor(0x3c, 0x96, 0xff, alpha), width + reach * glow));
        painter.drawRoundedRect(rect, radius, radius);
    }
    painter.setPen(QPen(QBrush(light), width));
    painter.drawRoundedRect(rect, radius, radius);
    painter.restore();
}

} // namespace Veshiru
