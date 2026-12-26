// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// Controller button names for the home screen's hints. Which names a controller uses comes from
// Satsuma's main screen (gitlab.com/FilDev/Satsuma, src/yuzu/game/home_screen.cpp, GPL-3.0).

#pragma once

#include <string>

#include <QPainter>
#include <QPolygonF>
#include <QRectF>

#include "common/param_package.h"
#include "common/settings.h"

namespace Veshiru {

/// Face buttons by position, on the Switch layout Veshiru maps controllers to.
enum class FaceButton {
    East,  ///< Switch A, Xbox B, PlayStation Circle
    South, ///< Switch B, Xbox A, PlayStation Cross
    North, ///< Switch X, Xbox Y, PlayStation Triangle
    West,  ///< Switch Y, Xbox X, PlayStation Square
};

enum class ButtonNames { Keyboard, Switch, Xbox, PlayStation };

/// The names on player 1's controller, from its USB vendor. SDL keeps that in the GUID, low byte
/// first, in hex digits 8 to 11.
inline ButtonNames DetectButtonNames() {
    const Common::ParamPackage params{
        Settings::values.players.GetValue()[0].buttons[Settings::NativeButton::A]};
    const std::string engine = params.Get("engine", "");
    if (engine.empty() || engine == "keyboard") {
        return ButtonNames::Keyboard;
    }
    const std::string guid = params.Get("guid", "");
    if (engine != "sdl" || guid.size() < 12) {
        return ButtonNames::Xbox;
    }
    const std::string vendor = guid.substr(10, 2) + guid.substr(8, 2);
    if (vendor == "054c") {
        return ButtonNames::PlayStation;
    }
    return vendor == "057e" ? ButtonNames::Switch : ButtonNames::Xbox;
}

inline void PaintFaceButton(QPainter& painter, const QRectF& rect, FaceButton button,
                            ButtonNames names) {
    const QColor disc{0xe6, 0xf0, 0xff};
    const QColor mark{0x0a, 0x18, 0x38};
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(disc);
    painter.drawEllipse(rect);
    if (names == ButtonNames::PlayStation) {
        const QPointF c = rect.center();
        const qreal r = rect.width() * 0.23;
        painter.setPen(QPen(mark, rect.width() * 0.09, Qt::SolidLine, Qt::RoundCap,
                            Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        if (button == FaceButton::East) {
            painter.drawEllipse(c, r, r);
        } else if (button == FaceButton::South) {
            painter.drawLine(c + QPointF(-r, -r), c + QPointF(r, r));
            painter.drawLine(c + QPointF(-r, r), c + QPointF(r, -r));
        } else if (button == FaceButton::North) {
            QPolygonF triangle;
            triangle << c + QPointF(0, -r * 1.1) << c + QPointF(r * 1.1, r * 0.8)
                     << c + QPointF(-r * 1.1, r * 0.8);
            painter.drawPolygon(triangle);
        } else {
            painter.drawRect(QRectF(c.x() - r, c.y() - r, r * 2, r * 2));
        }
    } else {
        const bool xbox = names == ButtonNames::Xbox;
        QChar letter;
        switch (button) {
        case FaceButton::East:
            letter = QLatin1Char(xbox ? 'B' : 'A');
            break;
        case FaceButton::South:
            letter = QLatin1Char(xbox ? 'A' : 'B');
            break;
        case FaceButton::North:
            letter = QLatin1Char(xbox ? 'Y' : 'X');
            break;
        case FaceButton::West:
            letter = QLatin1Char(xbox ? 'X' : 'Y');
            break;
        }
        QFont font = painter.font();
        font.setPixelSize(qMax(8, qRound(rect.height() * 0.58)));
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(mark);
        painter.drawText(rect, Qt::AlignCenter, QString(letter));
    }
    painter.restore();
}

} // namespace Veshiru
