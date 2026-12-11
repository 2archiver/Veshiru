// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <cmath>

#include <QApplication>
#include <QDateTime>
#include <QConicalGradient>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QWheelEvent>

#include <SDL3/SDL.h>
#include <fmt/format.h>

#include "common/fs/path_util.h"
#include "common/settings.h"
#include "common/string_util.h"
#include "core/constants.h"
#include "core/core.h"
#include "core/hle/service/acc/profile_manager.h"
#include "core/hle/service/ns/home_menu_alias.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/game_list/game_list_p.h"
#include "qt_common/game_list/model.h"
#include "qt_common/game_list/satsuma_compat.h"
#include "veshiru/applets/home_menu_navigation.h"
#include "veshiru/applets/qt_home_menu.h"
#include "veshiru/util/controller_navigation.h"

namespace {

struct Switch2Theme {
    QColor bg;
    QColor empty_tile;
    QColor empty_tile_border;
    QColor dock_bg;
    QColor dock_shadow;
    QColor dock_focus_fill;
    QColor surface;
    QColor surface_alt;
    QColor border;
    QColor text_primary;
    QColor text_secondary;
    QColor accent_text;
    QColor grey_icon;
    QColor profile_ring;
    QColor badge_bg;
    QColor badge_fg;
    QColor modal_scrim;
};

Switch2Theme ThemeTokens(bool dark) {
    if (dark) {
        return {
            .bg = QColor(28, 28, 28),
            .empty_tile = QColor(37, 38, 42),
            .empty_tile_border = QColor(48, 50, 56),
            .dock_bg = QColor(46, 46, 46),
            .dock_shadow = QColor(0, 0, 0, 70),
            .dock_focus_fill = QColor(62, 64, 70),
            .surface = QColor(40, 42, 47),
            .surface_alt = QColor(54, 57, 64),
            .border = QColor(72, 76, 84),
            .text_primary = QColor(238, 238, 240),
            .text_secondary = QColor(168, 173, 182),
            .accent_text = QColor(74, 198, 242),
            .grey_icon = QColor(158, 163, 172),
            .profile_ring = QColor(58, 60, 66),
            .badge_bg = QColor(232, 232, 235),
            .badge_fg = QColor(28, 28, 28),
            .modal_scrim = QColor(8, 10, 14, 196),
        };
    }
    return {
        .bg = QColor(233, 233, 233),
        .empty_tile = QColor(245, 245, 245),
        .empty_tile_border = QColor(222, 224, 228),
        .dock_bg = QColor(241, 241, 241),
        .dock_shadow = QColor(0, 0, 0, 22),
        .dock_focus_fill = QColor(255, 255, 255),
        .surface = QColor(248, 248, 250),
        .surface_alt = QColor(234, 236, 240),
        .border = QColor(206, 210, 218),
        .text_primary = QColor(34, 36, 40),
        .text_secondary = QColor(102, 107, 116),
        .accent_text = QColor(50, 115, 197),
        .grey_icon = QColor(112, 112, 112),
        .profile_ring = QColor(255, 255, 255),
        .badge_bg = QColor(38, 40, 44),
        .badge_fg = QColor(238, 238, 240),
        .modal_scrim = QColor(24, 28, 34, 155),
    };
}

QLinearGradient MakeSwitch2FocusGradient(const QRectF& rect, double phase) {
    const double shift = 0.08 * std::sin(phase);
    QLinearGradient grad(rect.topLeft(), rect.bottomRight());
    grad.setColorAt(0.0, QColor(124, 214, 255));
    grad.setColorAt(std::clamp(0.46 + shift, 0.2, 0.8), QColor(218, 166, 236));
    grad.setColorAt(1.0, QColor(44, 122, 248));
    return grad;
}

// Veshiru's own selection ring: a rounded outline in the app icon's blue with two bright
// highlights that chase each other around the tile, drawn over a soft glow.
void PaintSpinningRing(QPainter& p, const QRectF& rect, qreal radius, double angle_deg, qreal width,
                       double strength) {
    const auto with_alpha = [strength](QColor color, int alpha) {
        color.setAlpha(static_cast<int>(alpha * strength));
        return color;
    };
    QConicalGradient ring(rect.center(), -angle_deg);
    const QColor base(46, 126, 255);
    const QColor hot(150, 236, 255);
    const QColor white(255, 255, 255);
    ring.setColorAt(0.00, with_alpha(white, 255));
    ring.setColorAt(0.07, with_alpha(hot, 255));
    ring.setColorAt(0.18, with_alpha(base, 235));
    ring.setColorAt(0.42, with_alpha(base, 205));
    ring.setColorAt(0.50, with_alpha(white, 245));
    ring.setColorAt(0.57, with_alpha(hot, 240));
    ring.setColorAt(0.68, with_alpha(base, 235));
    ring.setColorAt(0.92, with_alpha(base, 205));
    ring.setColorAt(1.00, with_alpha(white, 255));

    p.save();
    p.setBrush(Qt::NoBrush);
    QColor glow = hot;
    for (int pass = 3; pass >= 1; --pass) {
        glow.setAlpha(static_cast<int>(22 * strength));
        p.setPen(QPen(glow, width + pass * width * 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(rect, radius, radius);
    }
    p.setPen(QPen(QBrush(ring), width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawRoundedRect(rect, radius, radius);
    p.restore();
}

QColor CompatColorForProgram(u64 program_id) {
    const auto status = QtCommon::Game::FindSatsumaCompat(program_id);
    if (!status) {
        return {};
    }
    return QColor(QString::fromLatin1(status->color.data(), static_cast<int>(status->color.size())));
}

QPixmap RoundedPixmap(const QPixmap& src, int w, int h, qreal radius, qreal dpr) {
    if (src.isNull() || w <= 0 || h <= 0) {
        return {};
    }
    const int pw = std::max(1, static_cast<int>(w * dpr + 0.5));
    const int ph = std::max(1, static_cast<int>(h * dpr + 0.5));
    QImage out(pw, ph, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);

    QPixmap scaled = src.scaled(pw, ph, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    if (scaled.width() > pw || scaled.height() > ph) {
        scaled = scaled.copy((scaled.width() - pw) / 2, (scaled.height() - ph) / 2, pw, ph);
    }
    scaled.setDevicePixelRatio(1.0);

    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, pw, ph), radius * dpr, radius * dpr);
    p.setClipPath(clip);
    p.drawPixmap(0, 0, scaled);
    p.end();

    QPixmap result = QPixmap::fromImage(out);
    result.setDevicePixelRatio(dpr);
    return result;
}

QString ScreenshotsDirPath() {
    return QString::fromStdString(
        Common::FS::GetEdenPathString(Common::FS::EdenPath::ScreenshotsDir));
}

void PaintSwitch2DockIcon(QPainter& p, const QRectF& slot, int index, const Switch2Theme& tok) {
    const QPointF c = slot.center();
    const qreal s = slot.width() * 0.52;
    const qreal stroke = std::max<qreal>(1.6, slot.width() * 0.042);

    p.save();
    switch (index) {
    case 0: {
        // Online Play: Veshiru-blue globe outline (original icon)
        const QColor blue(46, 126, 255);
        const qreal r = s * 0.50;
        p.setPen(QPen(blue, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(c, r, r);
        p.drawEllipse(c, r * 0.42, r);
        p.drawLine(QPointF(c.x(), c.y() - r), QPointF(c.x(), c.y() + r));
        p.drawLine(QPointF(c.x() - r, c.y()), QPointF(c.x() + r, c.y()));
        const qreal lat = r * 0.5;
        const qreal half = std::sqrt(r * r - lat * lat);
        p.drawLine(QPointF(c.x() - half, c.y() - lat), QPointF(c.x() + half, c.y() - lat));
        p.drawLine(QPointF(c.x() - half, c.y() + lat), QPointF(c.x() + half, c.y() + lat));
        break;
    }
    case 1: {
        // Voice Chat: speech bubble with three dots (original icon)
        const QColor orange(232, 134, 42);
        const QRectF bubble(c.x() - s * 0.50, c.y() - s * 0.42, s * 1.0, s * 0.70);
        QPainterPath path;
        path.addRoundedRect(bubble, s * 0.20, s * 0.20);
        QPainterPath tail;
        tail.moveTo(bubble.left() + s * 0.22, bubble.bottom() - 1.0);
        tail.lineTo(bubble.left() + s * 0.16, bubble.bottom() + s * 0.20);
        tail.lineTo(bubble.left() + s * 0.42, bubble.bottom() - 1.0);
        tail.closeSubpath();
        path = path.united(tail);
        p.setPen(QPen(orange, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.setPen(Qt::NoPen);
        p.setBrush(orange);
        for (int d = -1; d <= 1; ++d) {
            p.drawEllipse(QPointF(bubble.center().x() + d * s * 0.24, bubble.center().y()),
                          stroke * 0.9, stroke * 0.9);
        }
        break;
    }
    case 2: {
        // News: green newspaper / speech card with corner block + lines
        const QColor green(56, 181, 74);
        const QRectF card(c.x() - s * 0.46, c.y() - s * 0.46, s * 0.92, s * 0.92);
        p.setPen(QPen(green, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(card, s * 0.15, s * 0.15);

        p.setBrush(green);
        p.setPen(Qt::NoPen);
        const QRectF thumb(card.left() + s * 0.14, card.top() + s * 0.16, s * 0.24, s * 0.24);
        p.drawRoundedRect(thumb, 1.5, 1.5);

        p.setPen(QPen(green, stroke * 0.85, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(thumb.right() + s * 0.10, thumb.top() + s * 0.06),
                   QPointF(card.right() - s * 0.14, thumb.top() + s * 0.06));
        p.drawLine(QPointF(thumb.right() + s * 0.10, thumb.bottom() - s * 0.06),
                   QPointF(card.right() - s * 0.14, thumb.bottom() - s * 0.06));
        p.drawLine(QPointF(card.left() + s * 0.14, card.top() + s * 0.56),
                   QPointF(card.right() - s * 0.14, card.top() + s * 0.56));
        p.drawLine(QPointF(card.left() + s * 0.14, card.top() + s * 0.74),
                   QPointF(card.right() - s * 0.14, card.top() + s * 0.74));
        break;
    }
    case 3: {
        // Nintendo eShop: coral-red shopping bag
        const QColor coral(230, 69, 54);
        p.setPen(QPen(coral, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        QPainterPath bag;
        const qreal top_y = c.y() - s * 0.20;
        const qreal bot_y = c.y() + s * 0.46;
        const qreal tw = s * 0.40;
        const qreal bw = s * 0.48;
        bag.moveTo(c.x() - tw, top_y);
        bag.lineTo(c.x() + tw, top_y);
        bag.lineTo(c.x() + bw, bot_y - s * 0.08);
        bag.quadTo(c.x() + bw, bot_y, c.x() + bw - s * 0.08, bot_y);
        bag.lineTo(c.x() - bw + s * 0.08, bot_y);
        bag.quadTo(c.x() - bw, bot_y, c.x() - bw, bot_y - s * 0.08);
        bag.closeSubpath();
        p.drawPath(bag);

        QPainterPath handle;
        handle.moveTo(c.x() - s * 0.20, top_y);
        handle.cubicTo(c.x() - s * 0.20, c.y() - s * 0.56, c.x() + s * 0.20, c.y() - s * 0.56,
                       c.x() + s * 0.20, top_y);
        p.drawPath(handle);
        break;
    }
    case 4: {
        // Album (Gallery): blue rounded frame with mountain peaks & sun
        const QColor blue(54, 125, 240);
        const QRectF frame(c.x() - s * 0.50, c.y() - s * 0.40, s * 1.00, s * 0.80);
        p.setPen(QPen(blue, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(frame, s * 0.14, s * 0.14);

        QPainterPath peaks;
        const qreal base_y = frame.bottom() - stroke * 0.4;
        peaks.moveTo(frame.left() + s * 0.10, base_y);
        peaks.lineTo(frame.left() + s * 0.34, frame.top() + s * 0.26);
        peaks.lineTo(frame.left() + s * 0.54, base_y - s * 0.10);
        peaks.lineTo(frame.left() + s * 0.72, frame.top() + s * 0.38);
        peaks.lineTo(frame.right() - s * 0.10, base_y);
        p.drawPath(peaks);

        p.setBrush(blue);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(frame.right() - s * 0.24, frame.top() + s * 0.22), s * 0.075,
                      s * 0.075);
        break;
    }
    case 5: {
        // GameShare: teal tray + two upward broadcast arcs
        const QColor teal(34, 180, 206);
        p.setPen(QPen(teal, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        QPainterPath tray;
        tray.moveTo(c.x() - s * 0.46, c.y() + s * 0.06);
        tray.lineTo(c.x() - s * 0.46, c.y() + s * 0.38);
        tray.lineTo(c.x() + s * 0.46, c.y() + s * 0.38);
        tray.lineTo(c.x() + s * 0.46, c.y() + s * 0.06);
        p.drawPath(tray);

        QPainterPath wave1;
        wave1.moveTo(c.x() - s * 0.32, c.y() - s * 0.18);
        wave1.quadTo(c.x(), c.y() - s * 0.44, c.x() + s * 0.32, c.y() - s * 0.18);
        p.drawPath(wave1);

        QPainterPath wave2;
        wave2.moveTo(c.x() - s * 0.22, c.y() + s * 0.02);
        wave2.quadTo(c.x(), c.y() - s * 0.18, c.x() + s * 0.22, c.y() + s * 0.02);
        p.drawPath(wave2);

        p.drawLine(QPointF(c.x() - s * 0.18, c.y() + s * 0.20),
                   QPointF(c.x() + s * 0.18, c.y() + s * 0.20));
        break;
    }
    case 6: {
        // Controllers: tilted Joy-Con outline
        p.translate(c);
        p.rotate(42.0);
        p.setPen(QPen(tok.grey_icon, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const QRectF body(-s * 0.24, -s * 0.56, s * 0.48, s * 1.12);
        p.drawRoundedRect(body, s * 0.22, s * 0.22);

        p.setBrush(tok.grey_icon);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(0.0, -s * 0.24), s * 0.10, s * 0.10);
        const qreal d = s * 0.12;
        const qreal r = s * 0.045;
        p.drawEllipse(QPointF(0.0, s * 0.14 - d), r, r);
        p.drawEllipse(QPointF(0.0, s * 0.14 + d), r, r);
        p.drawEllipse(QPointF(-d, s * 0.14), r, r);
        p.drawEllipse(QPointF(d, s * 0.14), r, r);
        break;
    }
    case 7: {
        // Virtual Game Cards: upright card outline with inner lower rectangle
        p.setPen(QPen(tok.grey_icon, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const QRectF card(c.x() - s * 0.34, c.y() - s * 0.46, s * 0.68, s * 0.92);
        p.drawRoundedRect(card, s * 0.08, s * 0.08);
        const QRectF inner(card.left() + s * 0.13, card.top() + s * 0.14, s * 0.42, s * 0.48);
        p.drawRoundedRect(inner, s * 0.03, s * 0.03);
        p.setBrush(tok.grey_icon);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(c.x(), card.bottom() - s * 0.13), s * 0.045, s * 0.045);
        break;
    }
    case 8: {
        // System Settings: sun / gear with 8 spokes
        p.setPen(QPen(tok.grey_icon, stroke, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        const qreal inner_r = s * 0.27;
        const qreal spoke_in = s * 0.36;
        const qreal spoke_out = s * 0.50;
        p.drawEllipse(c, inner_r, inner_r);
        for (int k = 0; k < 8; ++k) {
            const double ang = k * (3.141592653589793 / 4.0);
            const QPointF p1(c.x() + std::cos(ang) * spoke_in, c.y() + std::sin(ang) * spoke_in);
            const QPointF p2(c.x() + std::cos(ang) * spoke_out, c.y() + std::sin(ang) * spoke_out);
            p.drawLine(p1, p2);
        }
        break;
    }
    case 9: {
        // Sleep Mode: power symbol
        p.setPen(QPen(tok.grey_icon, stroke, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        const qreal r = s * 0.40;
        const QRectF arc_rect(c.x() - r, c.y() - r + s * 0.04, r * 2.0, r * 2.0);
        p.drawArc(arc_rect, 128 * 16, 284 * 16);
        p.drawLine(QPointF(c.x(), c.y() - r - s * 0.04), QPointF(c.x(), c.y() + s * 0.02));
        break;
    }
    default:
        break;
    }
    p.restore();
}

void PaintGameCardBadge(QPainter& p, const QRectF& rect, const QColor& color) {
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    QPainterPath card;
    const qreal r = rect.width() * 0.16;
    const qreal notch = rect.width() * 0.24;
    card.moveTo(rect.left() + r, rect.top());
    card.lineTo(rect.right() - notch, rect.top());
    card.lineTo(rect.right(), rect.top() + notch);
    card.lineTo(rect.right(), rect.bottom() - r);
    card.quadTo(rect.right(), rect.bottom(), rect.right() - r, rect.bottom());
    card.lineTo(rect.left() + r, rect.bottom());
    card.quadTo(rect.left(), rect.bottom(), rect.left(), rect.bottom() - r);
    card.lineTo(rect.left(), rect.top() + r);
    card.quadTo(rect.left(), rect.top(), rect.left() + r, rect.top());
    card.closeSubpath();
    p.drawPath(card);

    p.setBrush(QColor(0, 0, 0, 55));
    p.drawRoundedRect(
        QRectF(rect.left() + rect.width() * 0.24, rect.bottom() - rect.height() * 0.26,
               rect.width() * 0.52, rect.height() * 0.12),
        1.0, 1.0);
    p.restore();
}

void PaintButtonPill(QPainter& p, const QPointF& center, qreal radius, const QString& glyph,
                     const Switch2Theme& tok) {
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(tok.badge_bg);
    p.drawEllipse(center, radius, radius);
    QFont bf = p.font();
    bf.setPixelSize(std::max(10, static_cast<int>(radius * 1.25)));
    bf.setWeight(QFont::Bold);
    p.setFont(bf);
    p.setPen(tok.badge_fg);
    p.drawText(QRectF(center.x() - radius, center.y() - radius, radius * 2.0, radius * 2.0),
               Qt::AlignCenter, glyph);
    p.restore();
}

} // namespace

QtHomeMenuDialog::QtHomeMenuDialog(Core::System& system_, GameListModel* model_, QWidget* parent)
    : QDialog(parent), system{system_}, model{model_} {
    setObjectName(QStringLiteral("QtHomeMenuDialog"));
    setWindowTitle(tr("Veshiru HOME Menu"));
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint | Qt::WindowMinimizeButtonHint);
    resize(1280, 720);
    setMinimumSize(860, 520);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);

    dark_theme = UISettings::values.switch2_home_dark_theme.GetValue();
    if (SDL_WasInit(SDL_INIT_AUDIO) || SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_AudioSpec spec{};
        spec.format = SDL_AUDIO_F32;
        spec.channels = 1;
        spec.freq = 48000;
        cue_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (cue_stream != nullptr) {
            SDL_ResumeAudioStreamDevice(cue_stream);
        }
    }

    controller_navigation = new ControllerNavigation(system.HIDCore(), this, true);
    connect(
        controller_navigation, &ControllerNavigation::TriggerKeyboardEvent, this,
        [this](Qt::Key key) {
            if (!isActiveWindow()) {
                return;
            }
            if (key == Qt::Key_T) {
                key = Qt::Key_X;
            }
            QKeyEvent ev(QEvent::KeyPress, key, Qt::NoModifier);
            keyPressEvent(&ev);
        },
        Qt::QueuedConnection);

    if (model != nullptr) {
        connect(model, &QAbstractItemModel::dataChanged, this, [this] {
            art_cache.clear();
            ReloadEntries();
        });
        connect(model, &QAbstractItemModel::modelReset, this, [this] {
            art_cache.clear();
            ReloadEntries();
        });
        connect(model, &QAbstractItemModel::rowsInserted, this, [this] { ReloadEntries(); });
        connect(model, &QAbstractItemModel::rowsRemoved, this, [this] { ReloadEntries(); });
    }

    anim_timer = new QTimer(this);
    anim_timer->setInterval(16);
    connect(anim_timer, &QTimer::timeout, this, &QtHomeMenuDialog::UpdateAnimations);
    anim_timer->start();

    RefreshProfileBadge();
    ReloadEntries();
    scroll_px = target_scroll_px;
}

QtHomeMenuDialog::~QtHomeMenuDialog() {
    if (cue_stream != nullptr) {
        SDL_DestroyAudioStream(cue_stream);
    }
    if (controller_navigation != nullptr) {
        controller_navigation->UnloadController();
    }
}

void QtHomeMenuDialog::PlayCue(Cue cue) {
    if (cue_stream == nullptr) {
        return;
    }
    // Original cues synthesized here: a soft wooden tick for moving, a rising two-note
    // bell for confirming and a falling one for going back. Each note is a sine with a
    // quieter octave partial, a 2 ms attack and an exponential decay, so nothing clicks.
    constexpr int sample_rate = 48000;
    std::array<float, 19200> samples{};
    struct Note {
        double start_s;
        double freq;
        double decay;
        double gain;
    };
    std::array<Note, 2> notes{};
    std::size_t note_count = 0;
    switch (cue) {
    case Cue::Move:
        notes[note_count++] = {0.0, 1567.98, 140.0, 0.055};
        break;
    case Cue::Confirm:
        notes[note_count++] = {0.0, 1318.51, 38.0, 0.075};
        notes[note_count++] = {0.055, 1975.53, 30.0, 0.070};
        break;
    case Cue::Back:
        notes[note_count++] = {0.0, 1174.66, 42.0, 0.070};
        notes[note_count++] = {0.050, 880.00, 34.0, 0.065};
        break;
    }
    std::size_t used = 0;
    for (std::size_t n = 0; n < note_count; ++n) {
        const Note& note = notes[n];
        const std::size_t first = static_cast<std::size_t>(note.start_s * sample_rate);
        for (std::size_t i = first; i < samples.size(); ++i) {
            const double t = static_cast<double>(i - first) / sample_rate;
            const double envelope = std::exp(-t * note.decay) * (1.0 - std::exp(-t * 500.0));
            if (envelope < 1e-4 && t > 0.01) {
                used = std::max(used, i);
                break;
            }
            const double w = 6.283185307 * note.freq * t;
            samples[i] += static_cast<float>(note.gain * envelope *
                                             (std::sin(w) + 0.28 * std::sin(2.0 * w)));
            used = std::max(used, i + 1);
        }
    }
    SDL_ClearAudioStream(cue_stream);
    SDL_PutAudioStreamData(cue_stream, samples.data(),
                           static_cast<int>(used * sizeof(float)));
}

void QtHomeMenuDialog::RefreshProfileBadge() {
    profiles.clear();
    active_profile_pos = 0;

    const auto& pm = system.GetProfileManager();
    const s32 current_idx = Settings::values.current_user.GetValue();
    const std::size_t count = pm.GetUserCount();

    auto build_badge = [&](std::size_t idx) -> ProfileBadge {
        ProfileBadge badge;
        badge.name = tr("Player");
        const auto uuid_opt = pm.GetUser(idx);
        if (uuid_opt.has_value()) {
            Service::Account::ProfileBase base{};
            if (pm.GetProfileBase(*uuid_opt, base)) {
                const std::string utf8 = Common::StringFromFixedZeroTerminatedBuffer(
                    std::string_view{reinterpret_cast<const char*>(base.username.data()),
                                     base.username.size()},
                    base.username.size());
                if (!utf8.empty()) {
                    badge.name = QString::fromStdString(utf8);
                }
            }
            const auto avatar_path =
                Common::FS::GetEdenPath(Common::FS::EdenPath::NANDDir) /
                fmt::format("system/save/8000000000000010/su/avators/{}.jpg",
                            uuid_opt->FormattedString());
            badge.avatar.load(QString::fromStdString(Common::FS::PathToUTF8String(avatar_path)));
        }
        if (badge.avatar.isNull()) {
            badge.avatar.loadFromData(Core::Constants::ACCOUNT_BACKUP_JPEG.data(),
                                      static_cast<u32>(Core::Constants::ACCOUNT_BACKUP_JPEG.size()));
        }
        return badge;
    };

    if (count == 0) {
        profiles.push_back(build_badge(0));
        return;
    }

    const std::size_t active_idx =
        static_cast<std::size_t>(std::clamp<s32>(current_idx, 0, static_cast<s32>(count - 1)));
    active_profile_pos = static_cast<int>(active_idx);
    const std::size_t shown = std::min<std::size_t>(count, 4);
    for (std::size_t i = 0; i < shown; ++i) {
        profiles.push_back(build_badge(i));
    }
}

void QtHomeMenuDialog::ReloadEntries() {
    const QString previous_path = SelectedPath();
    all_entries.clear();
    if (model == nullptr) {
        RebuildFilteredEntries(previous_path);
        return;
    }

    QSet<QString> seen_paths;
    const auto collect_from = [&](auto&& self, const QStandardItem* parent) -> void {
        if (!parent) {
            return;
        }
        for (int row = 0; row < parent->rowCount(); ++row) {
            const QStandardItem* item = parent->child(row, GameListModel::COLUMN_NAME);
            if (!item) {
                continue;
            }
            const auto type = item->data(GameListItem::TypeRole).value<GameListItemType>();
            if (type == GameListItemType::Game) {
                const QString path = item->data(GameListItemPath::FullPathRole).toString();
                if (path.isEmpty() || seen_paths.contains(path)) {
                    continue;
                }
                seen_paths.insert(path);

                GameEntry entry;
                entry.program_id = item->data(GameListItemPath::ProgramIdRole).toULongLong();
                entry.title = item->data(GameListItemPath::TitleRole).toString();
                if (entry.title.isEmpty()) {
                    entry.title =
                        item->data(Qt::DisplayRole).toString().split(QLatin1Char('\n')).first();
                }
                entry.file_path = path;
                entry.file_type = item->data(GameListItemPath::FileTypeRole).toString();
                entry.version = item->data(GameListItemPath::VersionRole).toString();
                entry.raw_icon_bytes = item->data(GameListItemPath::IconDataRole).toByteArray();
                entry.is_missing = item->data(GameListItemPath::MissingRole).toBool();
                entry.is_switch2 = Service::NS::IsSwitch2ApplicationId(entry.program_id);
                entry.is_favorite = entry.program_id != 0 &&
                                    UISettings::values.favorited_ids.contains(entry.program_id);

                if (const QStandardItem* compat =
                        parent->child(row, GameListModel::COLUMN_COMPAT)) {
                    entry.compat_text = compat->data(Qt::ToolTipRole).toString();
                    if (entry.compat_text.isEmpty()) {
                        entry.compat_text = compat->data(Qt::DisplayRole).toString();
                    }
                }
                entry.compat_color = CompatColorForProgram(entry.program_id);
                if (const QStandardItem* size_item =
                        parent->child(row, GameListModel::COLUMN_SIZE)) {
                    entry.size_text = size_item->data(Qt::DisplayRole).toString();
                }
                if (const QStandardItem* play_item =
                        parent->child(row, GameListModel::COLUMN_PLAY_TIME)) {
                    entry.play_time_text = play_item->data(Qt::DisplayRole).toString();
                }

                all_entries.push_back(std::move(entry));
            } else if (item->hasChildren()) {
                self(self, item);
            }
        }
    };

    collect_from(collect_from, model->invisibleRootItem());
    std::sort(all_entries.begin(), all_entries.end(), [](const GameEntry& a, const GameEntry& b) {
        if (a.is_favorite != b.is_favorite) {
            return a.is_favorite > b.is_favorite;
        }
        return QString::localeAwareCompare(a.title, b.title) < 0;
    });

    RebuildFilteredEntries(previous_path);
}

QString QtHomeMenuDialog::SelectedPath() const {
    if (selected_idx < 0 || selected_idx >= static_cast<int>(filtered_indices.size())) {
        return {};
    }
    const int index = filtered_indices[selected_idx];
    return index >= 0 && index < static_cast<int>(all_entries.size()) ? all_entries[index].file_path
                                                                      : QString{};
}

void QtHomeMenuDialog::RebuildFilteredEntries(const QString& previous_path) {
    filtered_indices.clear();
    for (int i = 0; i < static_cast<int>(all_entries.size()); ++i) {
        const auto& e = all_entries[i];
        switch (category) {
        case FilterCategory::Switch2:
            if (!e.is_switch2) {
                continue;
            }
            break;
        case FilterCategory::Switch1:
            if (e.is_switch2) {
                continue;
            }
            break;
        case FilterCategory::Favorites:
            if (!e.is_favorite) {
                continue;
            }
            break;
        case FilterCategory::All:
            break;
        }
        filtered_indices.push_back(i);
    }

    if (!previous_path.isEmpty()) {
        for (int i = 0; i < static_cast<int>(filtered_indices.size()); ++i) {
            if (all_entries[filtered_indices[i]].file_path == previous_path) {
                selected_idx = i;
                ClampSelection();
                update();
                return;
            }
        }
    }
    ClampSelection();
    update();
}

double QtHomeMenuDialog::ComputeTargetScrollPx() const {
    if (filtered_indices.empty() || selected_idx <= 0) {
        return 0.0;
    }
    const double tile_size = std::clamp(std::min(width() * 0.2016, height() * 0.3583), 116.0, 405.0);
    const double gap = std::max(7.0, tile_size * 0.052);
    const double step = tile_size + gap;
    const double left_margin = width() * 0.0803;
    const double center_left = width() * 0.5 - tile_size * 0.5;
    return std::max(0.0, left_margin + selected_idx * step - center_left);
}

void QtHomeMenuDialog::ClampSelection() {
    if (filtered_indices.empty()) {
        selected_idx = 0;
        target_scroll_px = 0.0;
        scroll_px = 0.0;
        sheet_open = false;
        return;
    }
    selected_idx = std::clamp(selected_idx, 0, static_cast<int>(filtered_indices.size()) - 1);
    target_scroll_px = ComputeTargetScrollPx();
}

void QtHomeMenuDialog::MoveSelection(int delta_x, int delta_y) {
    if (!notice_open) {
        PlayCue(Cue::Move);
    }
    if (notice_open) {
        return;
    }
    if (album_open) {
        if (screenshots.empty()) {
            return;
        }
        if (album_viewer_open) {
            const int count = static_cast<int>(screenshots.size());
            const int next = std::clamp(selected_album_idx + delta_x + delta_y, 0, count - 1);
            if (next != selected_album_idx) {
                selected_album_idx = next;
                full_screenshot_path.clear();
                full_screenshot_pixmap = {};
                update();
            }
            return;
        }
        const int cols = std::max(2, std::min(4, (width() - 120) / 240));
        const int count = static_cast<int>(screenshots.size());
        selected_album_idx =
            std::clamp(selected_album_idx + delta_x + delta_y * cols, 0, count - 1);
        target_album_scroll_row = static_cast<double>(selected_album_idx / cols);
        update();
        return;
    }
    if (sheet_open) {
        selected_sheet_action =
            HomeMenuNavigation::MoveSheetSelection(selected_sheet_action, delta_x + delta_y);
        update();
        return;
    }

    if (delta_y > 0) {
        selected_dock_action = std::clamp(last_dock_action, 0,
                                          HomeMenuNavigation::Switch2DockActionCount - 1);
        update();
        return;
    }
    if (delta_y < 0 && selected_dock_action >= 0) {
        last_dock_action = selected_dock_action;
        selected_dock_action = -1;
        update();
        return;
    }
    if (selected_dock_action >= 0) {
        selected_dock_action =
            HomeMenuNavigation::MoveSwitch2DockSelection(selected_dock_action, delta_x);
        last_dock_action = selected_dock_action;
        update();
        return;
    }

    if (filtered_indices.empty()) {
        return;
    }
    const int count = static_cast<int>(filtered_indices.size());
    selected_idx = std::clamp(selected_idx + delta_x, 0, count - 1);
    target_scroll_px = ComputeTargetScrollPx();
    update();
}

void QtHomeMenuDialog::ToggleTheme() {
    dark_theme = !dark_theme;
    UISettings::values.switch2_home_dark_theme = dark_theme;
    art_cache.clear();
    update();
}

void QtHomeMenuDialog::CycleCategory(int delta) {
    int next = (static_cast<int>(category) + delta) % 4;
    if (next < 0) {
        next += 4;
    }
    category = static_cast<FilterCategory>(next);
    sheet_open = false;
    RebuildFilteredEntries(SelectedPath());
}

void QtHomeMenuDialog::CycleUserProfile(int target_index) {
    const std::size_t count = system.GetProfileManager().GetUserCount();
    if (count <= 1) {
        return;
    }
    const s32 next = target_index >= 0
                         ? std::clamp<s32>(target_index, 0, static_cast<s32>(count - 1))
                         : (Settings::values.current_user.GetValue() + 1) %
                               static_cast<s32>(count);
    Settings::values.current_user = next;
    RefreshProfileBadge();
    update();
}

void QtHomeMenuDialog::LaunchSelected() {
    if (filtered_indices.empty()) {
        return;
    }
    const auto& entry = all_entries[filtered_indices[selected_idx]];
    if (entry.file_path.isEmpty() || entry.is_missing) {
        return;
    }
    const QString path = entry.file_path;
    const u64 program_id = entry.program_id;
    accept();
    emit LaunchGameRequested(path, program_id);
}

void QtHomeMenuDialog::ActivateSheetAction(int index) {
    if (filtered_indices.empty()) {
        return;
    }
    const auto& entry = all_entries[filtered_indices[selected_idx]];
    switch (index) {
    case 0:
        LaunchSelected();
        break;
    case 1:
        ToggleFavoriteSelected();
        break;
    case 2:
        emit OpenFolderRequested(entry.program_id, GameListOpenTarget::SaveData,
                                 entry.file_path.toStdString());
        break;
    case 3:
        emit OpenFolderRequested(entry.program_id, GameListOpenTarget::ModData,
                                 entry.file_path.toStdString());
        break;
    case 4:
        emit ConfigureGameRequested(entry.file_path.toStdString());
        break;
    default:
        break;
    }
}

void QtHomeMenuDialog::ActivateSwitch2DockAction(int index) {
    switch (index) {
    case 0:
        notice_open = true;
        notice_dock_idx = 0;
        notice_title = tr("Online Play");
        notice_body =
            tr("Online play services are unavailable in Veshiru's HOME Menu.");
        update();
        break;
    case 1:
        notice_open = true;
        notice_dock_idx = 1;
        notice_title = tr("Voice Chat");
        notice_body = tr("Voice chat is unavailable in Veshiru's HOME Menu.");
        update();
        break;
    case 2:
        notice_open = true;
        notice_dock_idx = 2;
        notice_title = tr("News");
        notice_body = tr("Library summary: %1 title(s) detected (%2 Switch 2, %3 Switch 1).")
                          .arg(all_entries.size())
                          .arg(std::count_if(all_entries.begin(), all_entries.end(),
                                             [](const GameEntry& e) { return e.is_switch2; }))
                          .arg(std::count_if(all_entries.begin(), all_entries.end(),
                                             [](const GameEntry& e) { return !e.is_switch2; }));
        update();
        break;
    case 3:
        notice_open = true;
        notice_dock_idx = 3;
        notice_title = tr("Store");
        notice_body =
            tr("The online store is not available in Veshiru's firmware-free HOME Menu.");
        update();
        break;
    case 4:
        OpenScreenshotsAlbum();
        break;
    case 5:
        notice_open = true;
        notice_dock_idx = 5;
        notice_title = tr("Local Share");
        notice_body = tr("Local sharing is unavailable in Veshiru's HOME Menu.");
        update();
        break;
    case 6:
        notice_open = true;
        notice_dock_idx = 6;
        notice_title = tr("Controllers");
        notice_body = tr("Controller navigation is active for Player 1 and Handheld inputs.\n"
                         "You can adjust controller mappings in Veshiru Configure.");
        update();
        break;
    case 7: {
        CycleCategory(1);
        const QString cat_name = category == FilterCategory::All       ? tr("All Titles")
                                 : category == FilterCategory::Switch2 ? tr("Switch 2 Titles")
                                 : category == FilterCategory::Switch1 ? tr("Switch 1 Titles")
                                                                       : tr("Favorites");
        notice_open = true;
        notice_dock_idx = 7;
        notice_title = tr("Game Cards — Filter");
        notice_body = tr("Showing: %1 (%2 title(s)).\nActivate again or press L / R to switch.")
                          .arg(cat_name)
                          .arg(filtered_indices.size());
        update();
        break;
    }
    case 8:
        ToggleTheme();
        break;
    case 9:
        reject();
        break;
    default:
        break;
    }
}

void QtHomeMenuDialog::OpenScreenshotsAlbum() {
    album_open = true;
    album_viewer_open = false;
    selected_album_idx = 0;
    album_scroll_row = 0.0;
    target_album_scroll_row = 0.0;
    LoadScreenshots();
    update();
}

void QtHomeMenuDialog::LoadScreenshots() {
    screenshots.clear();
    album_thumb_cache.clear();
    full_screenshot_path.clear();
    full_screenshot_pixmap = {};

    const QDir dir(ScreenshotsDirPath());
    if (!dir.exists()) {
        return;
    }

    const QStringList filters{QStringLiteral("*.png"), QStringLiteral("*.jpg"),
                              QStringLiteral("*.jpeg"), QStringLiteral("*.webp"),
                              QStringLiteral("*.bmp")};
    const QFileInfoList files =
        dir.entryInfoList(filters, QDir::Files | QDir::Readable, QDir::Time);

    for (const QFileInfo& fi : files) {
        ScreenshotEntry item;
        item.file_path = fi.absoluteFilePath();
        item.title = fi.completeBaseName();
        item.date_text = fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"));

        // Match Veshiru's screenshot naming: <16 hex title_id>_yyyy-MM-dd_hh-mm-ss-zzz
        const QString base = fi.completeBaseName();
        const int underscore = base.indexOf(QLatin1Char('_'));
        if (underscore == 16) {
            bool ok = false;
            const u64 tid = base.left(16).toULongLong(&ok, 16);
            if (ok) {
                for (const auto& game : all_entries) {
                    if (game.program_id == tid) {
                        item.title = game.title;
                        break;
                    }
                }
                const QString stamp = base.mid(17);
                const QDateTime dt =
                    QDateTime::fromString(stamp, QStringLiteral("yyyy-MM-dd_hh-mm-ss-zzz"));
                if (dt.isValid()) {
                    item.date_text = dt.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
                }
            }
        }
        screenshots.push_back(std::move(item));
    }
}

void QtHomeMenuDialog::OpenScreenshotsFolder() {
    const QString dir_path = ScreenshotsDirPath();
    if (!dir_path.isEmpty()) {
        Q_UNUSED(QDir().mkpath(dir_path));
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir_path));
    }
}

void QtHomeMenuDialog::OpenScreenshotInViewer(int index) {
    if (index < 0 || index >= static_cast<int>(screenshots.size())) {
        return;
    }
    selected_album_idx = index;
    album_viewer_open = true;
    full_screenshot_path.clear();
    full_screenshot_pixmap = {};
    update();
}

void QtHomeMenuDialog::ToggleFavoriteSelected() {
    if (filtered_indices.empty()) {
        return;
    }
    const u64 program_id = all_entries[filtered_indices[selected_idx]].program_id;
    if (program_id == 0) {
        return;
    }
    emit ToggleFavoriteRequested(program_id);
    ReloadEntries();
}

QPixmap QtHomeMenuDialog::GetArtForEntry(const GameEntry& entry, int target_size) {
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
    const QString cache_key = QStringLiteral("%1_%2").arg(entry.file_path).arg(target_size);
    if (const auto it = art_cache.constFind(cache_key); it != art_cache.constEnd()) {
        return it.value();
    }

    QPixmap raw;
    if (!entry.raw_icon_bytes.isEmpty()) {
        raw.loadFromData(entry.raw_icon_bytes);
    }

    QPixmap formatted;
    const qreal radius = std::clamp(target_size * 0.06, 10.0, 24.0);
    if (!raw.isNull()) {
        formatted = RoundedPixmap(raw, target_size, target_size, radius, dpr);
    } else {
        const int side = std::max(1, static_cast<int>(target_size * dpr + 0.5));
        QImage fallback(side, side, QImage::Format_ARGB32_Premultiplied);
        fallback.fill(Qt::transparent);
        QPainter fp(&fallback);
        fp.setRenderHint(QPainter::Antialiasing);
        const auto tok = ThemeTokens(dark_theme);
        fp.setPen(QPen(tok.border, std::max<qreal>(1.0, dpr)));
        fp.setBrush(tok.surface);
        fp.drawRoundedRect(QRectF(0.5, 0.5, side - 1.0, side - 1.0), radius * dpr, radius * dpr);
        QFont ff = font();
        ff.setPixelSize(std::max(12, side / 8));
        ff.setWeight(QFont::DemiBold);
        fp.setFont(ff);
        fp.setPen(tok.text_secondary);
        fp.drawText(QRectF(side * 0.1, side * 0.1, side * 0.8, side * 0.8),
                    Qt::AlignCenter | Qt::TextWordWrap, entry.title);
        fp.end();
        formatted = QPixmap::fromImage(fallback);
        formatted.setDevicePixelRatio(dpr);
    }

    art_cache.insert(cache_key, formatted);
    return formatted;
}

QPixmap QtHomeMenuDialog::GetScreenshotThumbnail(const QString& file_path, int w, int h) {
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
    const QString key = QStringLiteral("%1_%2x%3").arg(file_path).arg(w).arg(h);
    if (const auto it = album_thumb_cache.constFind(key); it != album_thumb_cache.constEnd()) {
        return it.value();
    }
    QPixmap raw(file_path);
    if (raw.isNull()) {
        return {};
    }
    QPixmap rounded = RoundedPixmap(raw, w, h, 10.0, dpr);
    album_thumb_cache.insert(key, rounded);
    return rounded;
}

QPixmap QtHomeMenuDialog::GetScreenshotFull(const QString& file_path) {
    if (full_screenshot_path == file_path && !full_screenshot_pixmap.isNull()) {
        return full_screenshot_pixmap;
    }
    full_screenshot_path = file_path;
    full_screenshot_pixmap = QPixmap(file_path);
    return full_screenshot_pixmap;
}

void QtHomeMenuDialog::UpdateAnimations() {
    focus_phase += 0.045;
    if (focus_phase > 6.2831853) {
        focus_phase -= 6.2831853;
    }
    // One turn of the selection ring every 2.4 seconds at the 16 ms tick.
    ring_angle = std::fmod(ring_angle + 2.4, 360.0);
    if (selected_idx != lift_idx || selected_dock_action != lift_dock) {
        lift_idx = selected_idx;
        lift_dock = selected_dock_action;
        select_lift = 0.0;
    }
    if (select_lift < 1.0) {
        select_lift = std::min(1.0, select_lift + 0.09);
    }

    bool dirty = false;
    const double diff = target_scroll_px - scroll_px;
    if (std::abs(diff) > 0.4) {
        scroll_px += diff * 0.24;
        dirty = true;
    } else if (scroll_px != target_scroll_px) {
        scroll_px = target_scroll_px;
        dirty = true;
    }

    const double adiff = target_album_scroll_row - album_scroll_row;
    if (std::abs(adiff) > 0.005) {
        album_scroll_row += adiff * 0.25;
        dirty = true;
    } else if (album_scroll_row != target_album_scroll_row) {
        album_scroll_row = target_album_scroll_row;
        dirty = true;
    }

    const double sheet_target = sheet_open ? 1.0 : 0.0;
    const double sdiff = sheet_target - sheet_anim;
    if (std::abs(sdiff) > 0.005) {
        sheet_anim += sdiff * 0.28;
        dirty = true;
    } else if (sheet_anim != sheet_target) {
        sheet_anim = sheet_target;
        dirty = true;
    }

    if (dirty || !album_open) {
        update();
    }
}

void QtHomeMenuDialog::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    tile_targets.clear();
    ui_targets.clear();

    PaintSwitch2Home(p);

    if (sheet_anim > 0.01 && !filtered_indices.empty()) {
        PaintGameSheet(p);
    }
    if (album_open) {
        PaintScreenshotsAlbum(p);
    }
    if (notice_open) {
        PaintNoticeOverlay(p);
    }
}

void QtHomeMenuDialog::PaintSwitch2Home(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    p.fillRect(rect(), tok.bg);

    PaintTopBar(p);
    PaintTileRow(p);
    PaintSwitch2Dock(p);
    PaintFooter(p);
}

void QtHomeMenuDialog::PaintTopBar(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    const qreal avatar_d = std::clamp(height() * 0.085, 40.0, 92.0);
    const qreal top_y = height() * 0.0633;
    const qreal left_x = width() * 0.0384;
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());

    // Top-left user profile icon(s)
    for (int i = 0; i < static_cast<int>(profiles.size()); ++i) {
        const qreal x = left_x + i * (avatar_d + avatar_d * 0.28);
        const QRectF badge_rect(x, top_y, avatar_d, avatar_d);
        const bool is_active = (i == active_profile_pos);

        if (!dark_theme) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 22));
            p.drawEllipse(badge_rect.translated(0, 1.5).adjusted(-2, -2, 2, 2));
        }

        p.setPen(QPen(is_active ? tok.profile_ring : tok.border, is_active ? 2.5 : 1.5));
        p.setBrush(tok.surface);
        p.drawEllipse(badge_rect.adjusted(-1.5, -1.5, 1.5, 1.5));

        if (!profiles[i].avatar.isNull()) {
            const auto avatar = RoundedPixmap(profiles[i].avatar, static_cast<int>(avatar_d),
                                              static_cast<int>(avatar_d), avatar_d * 0.5, dpr);
            p.drawPixmap(badge_rect, avatar, avatar.rect());
        }
        ui_targets.push_back({badge_rect.adjusted(-4, -4, 4, 4), i, QStringLiteral("profile")});
    }

    // Top-right status cluster: Clock + Wi-Fi + Battery
    const qreal right_margin = width() * 0.042;
    const qreal status_cy = top_y + avatar_d * 0.44;
    const qreal bat_w = std::clamp(height() * 0.036, 26.0, 40.0);
    const qreal bat_h = bat_w * 0.54;
    const qreal bat_x = width() - right_margin - bat_w - 3.0;
    const QRectF bat_rect(bat_x, status_cy - bat_h * 0.5, bat_w, bat_h);

    // Battery outline + terminal nub + green charging fill + bolt
    p.setPen(QPen(tok.text_primary, 1.6));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(bat_rect, 3.0, 3.0);
    p.setPen(Qt::NoPen);
    p.setBrush(tok.text_primary);
    p.drawRoundedRect(QRectF(bat_rect.right() + 1.0, status_cy - bat_h * 0.22, 3.0, bat_h * 0.44),
                      1.0, 1.0);

    const QRectF bat_fill = bat_rect.adjusted(2.5, 2.5, -2.5, -2.5);
    p.setBrush(QColor(44, 230, 75));
    p.drawRoundedRect(bat_fill, 1.5, 1.5);

    // Subtle lightning bolt inside battery
    QPainterPath bolt;
    const QPointF bc = bat_rect.center();
    bolt.moveTo(bc.x() + bat_h * 0.06, bc.y() - bat_h * 0.28);
    bolt.lineTo(bc.x() - bat_h * 0.14, bc.y() + bat_h * 0.02);
    bolt.lineTo(bc.x() + bat_h * 0.02, bc.y() + bat_h * 0.02);
    bolt.lineTo(bc.x() - bat_h * 0.06, bc.y() + bat_h * 0.28);
    bolt.lineTo(bc.x() + bat_h * 0.16, bc.y() - bat_h * 0.02);
    bolt.lineTo(bc.x() - bat_h * 0.01, bc.y() - bat_h * 0.02);
    bolt.closeSubpath();
    p.setBrush(dark_theme ? QColor(24, 24, 24) : QColor(255, 255, 255));
    p.drawPath(bolt);

    // Wi-Fi arcs
    const qreal wifi_r = bat_h * 0.88;
    const qreal wifi_cx = bat_x - wifi_r * 1.45;
    const qreal wifi_by = status_cy + bat_h * 0.36;
    p.setPen(QPen(tok.text_primary, std::max<qreal>(1.6, bat_h * 0.11), Qt::SolidLine,
                  Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    for (int arc = 0; arc < 3; ++arc) {
        const qreal r = wifi_r * (0.42 + arc * 0.28);
        p.drawArc(QRectF(wifi_cx - r, wifi_by - r, r * 2.0, r * 2.0), 48 * 16, 84 * 16);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(tok.text_primary);
    p.drawEllipse(QPointF(wifi_cx, wifi_by - 1.5), bat_h * 0.10, bat_h * 0.10);

    // Clock (respecting 12h AM/PM or 24h)
    const QTime now = QTime::currentTime();
    const bool use_12h =
        QLocale::system().timeFormat(QLocale::ShortFormat).contains(QStringLiteral("AP"),
                                                                    Qt::CaseInsensitive);
    const int clock_px = std::clamp(static_cast<int>(height() * 0.028), 16, 30);
    QFont clock_font = font();
    clock_font.setPixelSize(clock_px);
    clock_font.setWeight(QFont::DemiBold);
    p.setFont(clock_font);
    p.setPen(tok.text_primary);

    const qreal clock_right = wifi_cx - wifi_r * 1.35;
    if (use_12h) {
        const QString time_str = now.toString(QStringLiteral("h:mm"));
        const QString ap_str = now.toString(QStringLiteral("AP"));
        QFont ap_font = font();
        ap_font.setPixelSize(std::max(10, static_cast<int>(clock_px * 0.56)));
        ap_font.setWeight(QFont::Bold);

        const int ap_w = QFontMetrics(ap_font).horizontalAdvance(ap_str);
        const int time_w = QFontMetrics(clock_font).horizontalAdvance(time_str);
        p.drawText(QRectF(clock_right - ap_w - 4 - time_w - 8, status_cy - clock_px * 0.65,
                          time_w + 8, clock_px * 1.3),
                   Qt::AlignRight | Qt::AlignVCenter, time_str);
        p.setFont(ap_font);
        p.drawText(QRectF(clock_right - ap_w, status_cy - clock_px * 0.42, ap_w + 2,
                          clock_px * 1.0),
                   Qt::AlignLeft | Qt::AlignVCenter, ap_str);
    } else {
        const QString time_str = now.toString(QStringLiteral("HH:mm"));
        const int time_w = p.fontMetrics().horizontalAdvance(time_str);
        p.drawText(QRectF(clock_right - time_w - 8, status_cy - clock_px * 0.65, time_w + 8,
                          clock_px * 1.3),
                   Qt::AlignRight | Qt::AlignVCenter, time_str);
    }
}

void QtHomeMenuDialog::PaintTileRow(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    const double tile_size = std::clamp(std::min(width() * 0.2016, height() * 0.3583), 116.0, 405.0);
    const double gap = std::max(7.0, tile_size * 0.052);
    const double step = tile_size + gap;
    const double row_y = height() * 0.2774;
    const double left_margin = width() * 0.0803;
    const double radius = std::clamp(tile_size * 0.078, 10.0, 30.0);

    const int game_count = static_cast<int>(filtered_indices.size());
    const int min_slots =
        std::max(6, static_cast<int>(std::ceil((width() - left_margin + scroll_px) / step)) + 1);
    const int slot_count = std::max(game_count, min_slots);

    // Floating title above selected game tile
    if (!filtered_indices.empty() && selected_dock_action < 0) {
        const auto& current = all_entries[filtered_indices[selected_idx]];
        const double selected_left = left_margin + selected_idx * step - scroll_px;
        const int title_px = std::clamp(static_cast<int>(height() * 0.026), 15, 28);
        QFont title_font = font();
        title_font.setPixelSize(title_px);
        title_font.setWeight(QFont::DemiBold);
        p.setFont(title_font);

        const qreal icon_w = title_px * 0.60;
        const qreal icon_h = title_px * 0.80;
        const qreal title_y = row_y - title_px * 1.75;
        const qreal max_w = std::max<qreal>(tile_size * 1.4, width() * 0.52);
        const QString elided =
            p.fontMetrics().elidedText(current.title, Qt::ElideRight, static_cast<int>(max_w));
        const qreal text_w = p.fontMetrics().horizontalAdvance(elided);
        const qreal total_w = icon_w + 8.0 + text_w;
        const qreal title_x = std::clamp(selected_left, left_margin * 0.5,
                                         std::max(left_margin * 0.5, width() - total_w - 24.0));

        PaintGameCardBadge(p, QRectF(title_x, title_y + (title_px - icon_h) * 0.5, icon_w, icon_h),
                           tok.accent_text);
        p.setPen(tok.accent_text);
        p.drawText(QRectF(title_x + icon_w + 8.0, title_y - 2.0, text_w + 6.0, title_px + 8.0),
                   Qt::AlignLeft | Qt::AlignVCenter, elided);
    }

    // Tiles & empty Switch 2 placeholder slots
    for (int i = 0; i < slot_count; ++i) {
        const double x = left_margin + i * step - scroll_px;
        if (x + tile_size < -30.0 || x > width() + 30.0) {
            continue;
        }
        QRectF tile(x, row_y, tile_size, tile_size);

        if (i < game_count) {
            const bool is_selected = (i == selected_idx && selected_dock_action < 0);
            const bool is_hovered = (i == hovered_tile_idx && !is_selected);
            // The focused tile eases up to 5% larger; ease-out cubic.
            const double lift = is_selected ? 1.0 - std::pow(1.0 - select_lift, 3.0) : 0.0;
            if (lift > 0.0) {
                const qreal grow = tile_size * 0.05 * lift * 0.5;
                tile.adjust(-grow, -grow, grow, grow);
            }
            const auto art = GetArtForEntry(all_entries[filtered_indices[i]],
                                            static_cast<int>(tile_size));
            p.drawPixmap(tile, art, art.rect());

            if (is_selected) {
                const qreal ring_pad = std::max(4.0, tile_size * 0.02);
                const QRectF ring_rect = tile.adjusted(-ring_pad, -ring_pad, ring_pad, ring_pad);
                PaintSpinningRing(p, ring_rect, radius + ring_pad, ring_angle,
                                  std::max(3.0, tile_size * 0.016), 0.55 + 0.45 * lift);
            } else if (is_hovered) {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(tok.border, 2.0));
                p.drawRoundedRect(tile.adjusted(-2, -2, 2, 2), radius + 2, radius + 2);
            }

            tile_targets.push_back({tile, i, QStringLiteral("tile")});
        } else {
            p.setPen(Qt::NoPen);
            p.setBrush(tok.empty_tile);
            p.drawRoundedRect(tile, radius, radius);
        }
    }

    if (filtered_indices.empty()) {
        QFont empty_font = font();
        empty_font.setPixelSize(std::clamp(static_cast<int>(height() * 0.022), 14, 22));
        p.setFont(empty_font);
        p.setPen(tok.text_secondary);
        p.drawText(QRectF(left_margin, row_y + tile_size + 14.0, width() - left_margin * 2.0, 28.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   category == FilterCategory::All
                       ? tr("No games found. Add a game directory in Veshiru to show titles here.")
                       : tr("No titles match this filter. Press L / R or select Game Cards "
                            "to switch."));
    }
}

void QtHomeMenuDialog::PaintSwitch2Dock(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);

    const std::array<QString, HomeMenuNavigation::Switch2DockActionCount> labels{{
        tr("Online Play"),
        tr("Voice Chat"),
        tr("News"),
        tr("Store"),
        tr("Album"),
        tr("Local Share"),
        tr("Controllers"),
        tr("Game Cards"),
        tr("System Settings"),
        tr("Sleep Mode"),
    }};

    const double dock_h = std::clamp(height() * 0.1293, 58.0, 150.0);
    const double icon_d = dock_h * 0.79;
    const double spacing = dock_h * 0.087;
    const double pad_x = dock_h * 0.10;
    const double dock_w = labels.size() * icon_d + (labels.size() - 1) * spacing + pad_x * 2.0;
    const double dock_y = height() * 0.7132;
    const QRectF dock((width() - dock_w) * 0.5, dock_y, dock_w, dock_h);

    p.setPen(Qt::NoPen);
    p.setBrush(tok.dock_bg);
    p.drawRoundedRect(dock, dock_h * 0.5, dock_h * 0.5);

    const int focused_idx = selected_dock_action >= 0 ? selected_dock_action : hovered_dock_idx;
    for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
        const QRectF button(dock.left() + pad_x + i * (icon_d + spacing),
                            dock.top() + (dock_h - icon_d) * 0.5, icon_d, icon_d);
        const bool is_focused = (focused_idx == i);

        if (is_focused) {
            p.setPen(Qt::NoPen);
            p.setBrush(tok.dock_focus_fill);
            p.drawEllipse(button.adjusted(-3, -3, 3, 3));

            const QRectF ring_rect = button.adjusted(-3.5, -3.5, 3.5, 3.5);
            QConicalGradient ring(ring_rect.center(), focus_phase * 57.2957795);
            ring.setColorAt(0.0, QColor(201, 170, 234));
            ring.setColorAt(0.16, QColor(247, 211, 219));
            ring.setColorAt(0.32, QColor(233, 183, 223));
            ring.setColorAt(0.48, QColor(129, 118, 235));
            ring.setColorAt(0.64, QColor(112, 129, 240));
            ring.setColorAt(0.78, QColor(202, 250, 245));
            ring.setColorAt(0.90, QColor(27, 100, 238));
            ring.setColorAt(1.0, QColor(201, 170, 234));
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QBrush(ring), std::max<qreal>(2.5, dock_h * 0.038)));
            p.drawEllipse(ring_rect);
        }

        PaintSwitch2DockIcon(p, button, i, tok);
        ui_targets.push_back({button.adjusted(-4, -4, 4, 4), i, QStringLiteral("switch2_dock")});
    }

    if (focused_idx >= 0 && focused_idx < static_cast<int>(labels.size())) {
        const QRectF focused_btn(dock.left() + pad_x + focused_idx * (icon_d + spacing),
                                 dock.top() + (dock_h - icon_d) * 0.5, icon_d, icon_d);
        const int label_px = std::clamp(static_cast<int>(height() * 0.022), 13, 22);
        QFont lf = font();
        lf.setPixelSize(label_px);
        lf.setWeight(QFont::DemiBold);
        p.setFont(lf);
        p.setPen(tok.accent_text);

        const QString& text = labels[focused_idx];
        const qreal tw = p.fontMetrics().horizontalAdvance(text) + 16.0;
        const qreal lx = std::clamp(focused_btn.center().x() - tw * 0.5, 24.0,
                                    std::max(24.0, width() - tw - 24.0));
        p.drawText(QRectF(lx, dock.bottom() + 8.0, tw, label_px + 10.0), Qt::AlignCenter, text);
    }
}

void QtHomeMenuDialog::PaintFooter(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    const qreal left_x = width() * 0.0384;
    const qreal footer_y = height() * 0.922;

    // Bottom-left Switch 2 handheld/controller status icon + 4 player LED dots
    const qreal led_size = std::clamp(height() * 0.0055, 3.5, 6.0);
    const qreal led_gap = led_size * 0.65;
    const qreal console_h = std::clamp(height() * 0.032, 20.0, 34.0);
    const qreal console_w = console_h * 1.85;
    const qreal led_x = left_x;
    const qreal led_top = footer_y + (console_h - (4 * led_size + 3 * led_gap)) * 0.5;
    for (int i = 0; i < 4; ++i) {
        p.setPen(Qt::NoPen);
        p.setBrush(i == 0 ? QColor(76, 217, 100) : tok.grey_icon);
        p.drawRect(QRectF(led_x, led_top + i * (led_size + led_gap), led_size, led_size));
    }

    const qreal cx = led_x + led_size + 8.0;
    const QRectF body(cx, footer_y, console_w, console_h);
    p.setPen(QPen(tok.text_primary, 1.6));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(body, console_h * 0.22, console_h * 0.22);
    const qreal jc_w = console_w * 0.22;
    p.drawLine(QPointF(body.left() + jc_w, body.top()),
               QPointF(body.left() + jc_w, body.bottom()));
    p.drawLine(QPointF(body.right() - jc_w, body.top()),
               QPointF(body.right() - jc_w, body.bottom()));

    // Bottom-right circular button badges matching Switch 2 HOME Menu
    const int footer_px = std::clamp(static_cast<int>(height() * 0.021), 13, 21);
    QFont ff = font();
    ff.setPixelSize(footer_px);
    ff.setWeight(QFont::Medium);
    p.setFont(ff);

    const qreal pill_r = footer_px * 0.62;
    const qreal cy = footer_y + console_h * 0.5;
    qreal cursor_right = width() * 0.958;

    auto draw_footer_action = [&](const QString& btn_glyph, const QString& label,
                                  const QString& action_name) {
        const qreal label_w = p.fontMetrics().horizontalAdvance(label);
        const qreal total_w = pill_r * 2.0 + 8.0 + label_w;
        const qreal start_x = cursor_right - total_w;
        PaintButtonPill(p, QPointF(start_x + pill_r, cy), pill_r, btn_glyph, tok);
        p.setPen(tok.text_primary);
        p.drawText(QRectF(start_x + pill_r * 2.0 + 8.0, cy - footer_px * 0.75, label_w + 4.0,
                          footer_px * 1.5),
                   Qt::AlignLeft | Qt::AlignVCenter, label);
        ui_targets.push_back({QRectF(start_x - 6, cy - pill_r - 6, total_w + 12, pill_r * 2 + 12),
                              -1, action_name});
        cursor_right = start_x - 28.0;
    };

    if (selected_dock_action >= 0) {
        draw_footer_action(QStringLiteral("A"), tr("OK"), QStringLiteral("footer_ok"));
        draw_footer_action(QStringLiteral("+"), tr("Options"), QStringLiteral("sheet"));
    } else if (!filtered_indices.empty()) {
        draw_footer_action(QStringLiteral("A"), tr("OK"), QStringLiteral("start"));
        draw_footer_action(QStringLiteral("+"), tr("Options"), QStringLiteral("sheet"));
    } else {
        draw_footer_action(QStringLiteral("B"), tr("Close"), QStringLiteral("exit"));
    }
}

void QtHomeMenuDialog::PaintGameSheet(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    const auto& entry = all_entries[filtered_indices[selected_idx]];

    p.save();
    p.setOpacity(sheet_anim);
    p.fillRect(rect(), tok.modal_scrim);

    const double sheet_w = std::min(680.0, width() - 80.0);
    const double sheet_h = 370.0;
    const double slide = (1.0 - sheet_anim) * 24.0;
    const QRectF card((width() - sheet_w) * 0.5, (height() - sheet_h) * 0.5 + slide, sheet_w,
                      sheet_h);

    p.setPen(QPen(tok.border, 1.5));
    p.setBrush(tok.surface);
    p.drawRoundedRect(card, 18, 18);

    const QPixmap art = GetArtForEntry(entry, 154);
    p.drawPixmap(QRectF(card.left() + 26, card.top() + 26, 154, 154), art, art.rect());

    const double info_x = card.left() + 202;
    const double info_w = card.right() - info_x - 26;

    QFont tf = font();
    tf.setPixelSize(21);
    tf.setWeight(QFont::Bold);
    p.setFont(tf);
    p.setPen(tok.text_primary);
    p.drawText(QRectF(info_x, card.top() + 24, info_w - 28, 56),
               Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, entry.title);

    QFont mf = font();
    mf.setPixelSize(13);
    p.setFont(mf);
    p.setPen(tok.text_secondary);

    const QString tid = entry.program_id != 0
                            ? QString::fromStdString(fmt::format("{:016X}", entry.program_id))
                            : tr("Unknown");
    const QStringList rows{
        tr("Title ID: %1").arg(tid),
        tr("Format: %1   ·   Version: %2")
            .arg(entry.file_type.isEmpty() ? tr("Unknown") : entry.file_type,
                 entry.version.isEmpty() ? tr("Base") : entry.version),
        tr("Size: %1   ·   Play Time: %2")
            .arg(entry.size_text.isEmpty() ? tr("—") : entry.size_text,
                 entry.play_time_text.isEmpty() ? tr("Never Played") : entry.play_time_text),
        tr("Compatibility: %1")
            .arg(entry.compat_text.isEmpty() ? tr("Not listed") : entry.compat_text),
    };
    double ry = card.top() + 90;
    for (const QString& line : rows) {
        p.drawText(QRectF(info_x, ry, info_w, 24), Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(line, Qt::ElideRight, static_cast<int>(info_w)));
        ry += 26;
    }

    struct SheetBtn {
        QString label;
        QString action;
    };
    const std::array<SheetBtn, HomeMenuNavigation::SheetActionCount> actions{{
        {tr("Start Game"), QStringLiteral("sheet_launch")},
        {entry.is_favorite ? tr("Unfavorite") : tr("Favorite"), QStringLiteral("sheet_favorite")},
        {tr("Save Folder"), QStringLiteral("sheet_saves")},
        {tr("Mod Folder"), QStringLiteral("sheet_mods")},
        {tr("Properties"), QStringLiteral("sheet_props")},
    }};
    double bx = card.left() + 26;
    const double by = card.bottom() - 64;
    const double bw = (sheet_w - 52 - 4 * 10) / 5.0;
    int action_index = 0;
    for (const auto& a : actions) {
        const QRectF br(bx, by, bw, 38);
        const bool selected = action_index++ == selected_sheet_action;
        const bool hov = hovered_action == a.action;
        if (selected) {
            const QLinearGradient ring = MakeSwitch2FocusGradient(br, focus_phase);
            p.setPen(QPen(QBrush(ring), 2.6));
            p.setBrush(tok.surface_alt);
        } else {
            p.setPen(QPen(hov ? tok.accent_text : tok.border, hov ? 1.8 : 1.0));
            p.setBrush(hov ? tok.surface_alt : tok.bg);
        }
        p.drawRoundedRect(br, 10, 10);
        p.setPen(tok.text_primary);
        p.drawText(br, Qt::AlignCenter, a.label);
        ui_targets.push_back({br, -1, a.action});
        bx += bw + 10;
    }

    const QRectF close_btn(card.right() - 40, card.top() + 14, 26, 26);
    p.setPen(QPen(tok.border, 1));
    p.setBrush(tok.surface_alt);
    p.drawEllipse(close_btn);
    p.setPen(tok.text_primary);
    p.drawText(close_btn, Qt::AlignCenter, QStringLiteral("✕"));
    ui_targets.push_back({close_btn, -1, QStringLiteral("sheet_close")});

    p.restore();
}

void QtHomeMenuDialog::PaintScreenshotsAlbum(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    p.save();
    p.fillRect(rect(), tok.bg);

    const qreal margin_x = width() * 0.045;
    const QRectF header_rect(margin_x, 22, width() - margin_x * 2.0, 48);

    // Album icon + heading
    PaintSwitch2DockIcon(p, QRectF(header_rect.left(), header_rect.top() + 4, 40, 40), 4, tok);
    QFont hf = font();
    hf.setPixelSize(24);
    hf.setWeight(QFont::DemiBold);
    p.setFont(hf);
    p.setPen(tok.text_primary);
    p.drawText(QRectF(header_rect.left() + 50, header_rect.top(), 240, 48),
               Qt::AlignLeft | Qt::AlignVCenter, tr("Album"));

    QFont subf = font();
    subf.setPixelSize(14);
    p.setFont(subf);
    p.setPen(tok.text_secondary);
    const QString count_text = screenshots.empty()
                                   ? tr("No screenshots")
                                   : tr("%1 screenshot(s)").arg(screenshots.size());
    p.drawText(QRectF(header_rect.left() + 145, header_rect.top() + 2, 260, 46),
               Qt::AlignLeft | Qt::AlignVCenter, count_text);

    // Top-right Open Folder & Close buttons
    const QRectF close_btn(header_rect.right() - 36, header_rect.top() + 6, 36, 36);
    const bool close_hov = hovered_action == QStringLiteral("album_close");
    p.setPen(QPen(close_hov ? tok.accent_text : tok.border, 1.4));
    p.setBrush(tok.surface);
    p.drawEllipse(close_btn);
    p.setPen(tok.text_primary);
    p.drawText(close_btn, Qt::AlignCenter, QStringLiteral("✕"));
    ui_targets.push_back({close_btn, -1, QStringLiteral("album_close")});

    const QString folder_lbl = tr("Open Screenshots Folder");
    const qreal folder_w = p.fontMetrics().horizontalAdvance(folder_lbl) + 30.0;
    const QRectF folder_btn(close_btn.left() - folder_w - 14.0, header_rect.top() + 6, folder_w,
                            36);
    const bool folder_hov = hovered_action == QStringLiteral("album_open_folder");
    p.setPen(QPen(folder_hov ? tok.accent_text : tok.border, 1.4));
    p.setBrush(folder_hov ? tok.surface_alt : tok.surface);
    p.drawRoundedRect(folder_btn, 18, 18);
    p.setPen(tok.text_primary);
    p.drawText(folder_btn, Qt::AlignCenter, folder_lbl);
    ui_targets.push_back({folder_btn, -1, QStringLiteral("album_open_folder")});

    p.setPen(QPen(tok.border, 1));
    p.drawLine(QPointF(margin_x, 82), QPointF(width() - margin_x, 82));

    const QRectF body_rect(margin_x, 96, width() - margin_x * 2.0, height() - 166);

    if (screenshots.empty()) {
        QFont ef = font();
        ef.setPixelSize(20);
        ef.setWeight(QFont::DemiBold);
        p.setFont(ef);
        p.setPen(tok.text_primary);
        p.drawText(body_rect.adjusted(0, -40, 0, -40), Qt::AlignCenter,
                   tr("No Veshiru screenshots found."));

        QFont pf = font();
        pf.setPixelSize(13);
        p.setFont(pf);
        p.setPen(tok.text_secondary);
        p.drawText(body_rect.adjusted(0, 18, 0, 18), Qt::AlignCenter,
                   tr("Screenshots folder: %1").arg(ScreenshotsDirPath()));
    } else if (album_viewer_open) {
        const auto& shot = screenshots[selected_album_idx];
        const QPixmap full = GetScreenshotFull(shot.file_path);
        const QRectF img_box = body_rect.adjusted(36, 8, -36, -54);
        if (!full.isNull()) {
            const QSizeF scaled =
                QSizeF(full.size()).scaled(img_box.size(), Qt::KeepAspectRatio);
            const QRectF dst(img_box.center().x() - scaled.width() * 0.5,
                             img_box.center().y() - scaled.height() * 0.5, scaled.width(),
                             scaled.height());
            p.drawPixmap(dst, full, full.rect());
        }

        QFont cap_f = font();
        cap_f.setPixelSize(15);
        cap_f.setWeight(QFont::DemiBold);
        p.setFont(cap_f);
        p.setPen(tok.text_primary);
        p.drawText(QRectF(body_rect.left(), body_rect.bottom() - 40, body_rect.width(), 32),
                   Qt::AlignCenter,
                   tr("%1  ·  %2  (%3 / %4)")
                       .arg(shot.title, shot.date_text)
                       .arg(selected_album_idx + 1)
                       .arg(screenshots.size()));

        if (selected_album_idx > 0) {
            const QRectF prev_btn(body_rect.left(), body_rect.center().y() - 24, 42, 42);
            p.setPen(QPen(tok.border, 1));
            p.setBrush(tok.surface);
            p.drawEllipse(prev_btn);
            p.setPen(tok.text_primary);
            p.drawText(prev_btn, Qt::AlignCenter, QStringLiteral("◀"));
            ui_targets.push_back({prev_btn, -1, QStringLiteral("album_prev")});
        }
        if (selected_album_idx + 1 < static_cast<int>(screenshots.size())) {
            const QRectF next_btn(body_rect.right() - 42, body_rect.center().y() - 24, 42, 42);
            p.setPen(QPen(tok.border, 1));
            p.setBrush(tok.surface);
            p.drawEllipse(next_btn);
            p.setPen(tok.text_primary);
            p.drawText(next_btn, Qt::AlignCenter, QStringLiteral("▶"));
            ui_targets.push_back({next_btn, -1, QStringLiteral("album_next")});
        }
    } else {
        const int cols = std::max(2, std::min(4, (width() - 120) / 240));
        const qreal gap = 18.0;
        const qreal card_w = (body_rect.width() - (cols - 1) * gap) / cols;
        const qreal thumb_h = card_w * (9.0 / 16.0);
        const qreal card_h = thumb_h + 44.0;

        p.save();
        p.setClipRect(body_rect);
        for (int i = 0; i < static_cast<int>(screenshots.size()); ++i) {
            const int r = i / cols;
            const int c = i % cols;
            const double y = body_rect.top() + (r - album_scroll_row) * (card_h + gap);
            if (y + card_h < body_rect.top() || y > body_rect.bottom()) {
                continue;
            }
            const QRectF card(body_rect.left() + c * (card_w + gap), y, card_w, card_h);
            const bool selected = (i == selected_album_idx);

            p.setPen(Qt::NoPen);
            p.setBrush(tok.surface);
            p.drawRoundedRect(card, 12, 12);

            const QRectF thumb_rect(card.left() + 6, card.top() + 6, card_w - 12, thumb_h - 6);
            const QPixmap thumb = GetScreenshotThumbnail(screenshots[i].file_path,
                                                         static_cast<int>(thumb_rect.width()),
                                                         static_cast<int>(thumb_rect.height()));
            if (!thumb.isNull()) {
                p.drawPixmap(thumb_rect, thumb, thumb.rect());
            }

            QFont tf = font();
            tf.setPixelSize(12);
            tf.setWeight(QFont::DemiBold);
            p.setFont(tf);
            p.setPen(tok.text_primary);
            p.drawText(QRectF(card.left() + 10, thumb_rect.bottom() + 4, card_w - 20, 18),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(screenshots[i].title, Qt::ElideRight,
                                                  static_cast<int>(card_w - 20)));

            QFont df = font();
            df.setPixelSize(11);
            p.setFont(df);
            p.setPen(tok.text_secondary);
            p.drawText(QRectF(card.left() + 10, thumb_rect.bottom() + 21, card_w - 20, 16),
                       Qt::AlignLeft | Qt::AlignVCenter, screenshots[i].date_text);

            if (selected) {
                const QLinearGradient ring = MakeSwitch2FocusGradient(card, focus_phase);
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QBrush(ring), 3.0));
                p.drawRoundedRect(card.adjusted(-2, -2, 2, 2), 14, 14);
            } else {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(tok.border, 1.0));
                p.drawRoundedRect(card, 12, 12);
            }

            ui_targets.push_back({card, i, QStringLiteral("album_item")});
        }
        p.restore();
    }

    // Album footer bar
    const qreal footer_y = height() - 44.0;
    QFont ff = font();
    ff.setPixelSize(14);
    ff.setWeight(QFont::Medium);
    p.setFont(ff);
    p.setPen(tok.text_secondary);
    const QString hint = album_viewer_open
                             ? tr("Left / Right: Browse    X: Open Folder    B / Esc: Back to Grid")
                             : tr("A / Enter: View    X: Open Folder    B / Esc: Back");
    p.drawText(QRectF(margin_x, footer_y, width() - margin_x * 2.0, 26),
               Qt::AlignRight | Qt::AlignVCenter, hint);
    p.restore();
}

void QtHomeMenuDialog::PaintNoticeOverlay(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    p.save();
    p.fillRect(rect(), tok.modal_scrim);

    const double w = std::min(520.0, width() - 80.0);
    const double h = 230.0;
    const QRectF card((width() - w) * 0.5, (height() - h) * 0.5, w, h);

    p.setPen(QPen(tok.border, 1.5));
    p.setBrush(tok.surface);
    p.drawRoundedRect(card, 18, 18);

    if (notice_dock_idx >= 0) {
        PaintSwitch2DockIcon(p, QRectF(card.left() + 24, card.top() + 22, 42, 42),
                             notice_dock_idx, tok);
    }

    QFont tf = font();
    tf.setPixelSize(20);
    tf.setWeight(QFont::Bold);
    p.setFont(tf);
    p.setPen(tok.text_primary);
    p.drawText(QRectF(card.left() + 78, card.top() + 24, w - 104, 38),
               Qt::AlignLeft | Qt::AlignVCenter, notice_title);

    QFont bf = font();
    bf.setPixelSize(14);
    p.setFont(bf);
    p.setPen(tok.text_secondary);
    p.drawText(QRectF(card.left() + 28, card.top() + 78, w - 56, 80),
               Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, notice_body);

    const bool has_configure = (notice_dock_idx == 6);
    if (has_configure) {
        const QRectF cfg_btn(card.right() - 280, card.bottom() - 56, 148, 36);
        const QRectF ok_btn(card.right() - 120, card.bottom() - 56, 94, 36);
        p.setPen(QPen(tok.border, 1.2));
        p.setBrush(tok.bg);
        p.drawRoundedRect(cfg_btn, 10, 10);
        p.setPen(tok.text_primary);
        p.drawText(cfg_btn, Qt::AlignCenter, tr("Configure Input"));
        ui_targets.push_back({cfg_btn, -1, QStringLiteral("notice_configure")});

        const QLinearGradient ring = MakeSwitch2FocusGradient(ok_btn, focus_phase);
        p.setPen(QPen(QBrush(ring), 2.4));
        p.setBrush(tok.surface_alt);
        p.drawRoundedRect(ok_btn, 10, 10);
        p.setPen(tok.text_primary);
        p.drawText(ok_btn, Qt::AlignCenter, tr("OK"));
        ui_targets.push_back({ok_btn, -1, QStringLiteral("notice_close")});
    } else {
        const QRectF ok_btn(card.right() - 128, card.bottom() - 56, 102, 36);
        const QLinearGradient ring = MakeSwitch2FocusGradient(ok_btn, focus_phase);
        p.setPen(QPen(QBrush(ring), 2.4));
        p.setBrush(tok.surface_alt);
        p.drawRoundedRect(ok_btn, 10, 10);
        p.setPen(tok.text_primary);
        p.drawText(ok_btn, Qt::AlignCenter, tr("OK"));
        ui_targets.push_back({ok_btn, -1, QStringLiteral("notice_close")});
    }

    p.restore();
}

void QtHomeMenuDialog::keyPressEvent(QKeyEvent* event) {
    switch (event->key()) {
    case Qt::Key_Escape:
    case Qt::Key_Backspace:
        PlayCue(Cue::Back);
        if (notice_open) {
            notice_open = false;
            update();
        } else if (album_open) {
            if (album_viewer_open) {
                album_viewer_open = false;
            } else {
                album_open = false;
            }
            update();
        } else if (sheet_open) {
            sheet_open = false;
            update();
        } else if (selected_dock_action >= 0 && !filtered_indices.empty()) {
            selected_dock_action = -1;
            update();
        } else {
            reject();
        }
        return;
    case Qt::Key_F11:
        isFullScreen() ? showNormal() : showFullScreen();
        return;
    case Qt::Key_Left:
    case Qt::Key_A:
        MoveSelection(-1, 0);
        return;
    case Qt::Key_Right:
    case Qt::Key_D:
        MoveSelection(1, 0);
        return;
    case Qt::Key_Up:
    case Qt::Key_W:
        MoveSelection(0, -1);
        return;
    case Qt::Key_Down:
    case Qt::Key_S:
        MoveSelection(0, 1);
        return;
    case Qt::Key_Home:
        if (!filtered_indices.empty() && !sheet_open && !album_open && !notice_open) {
            selected_dock_action = -1;
            selected_idx = 0;
            target_scroll_px = 0.0;
            update();
        }
        return;
    case Qt::Key_End:
        if (!filtered_indices.empty() && !sheet_open && !album_open && !notice_open) {
            selected_dock_action = -1;
            selected_idx = static_cast<int>(filtered_indices.size()) - 1;
            ClampSelection();
            update();
        }
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        PlayCue(Cue::Confirm);
        if (notice_open) {
            notice_open = false;
            update();
        } else if (album_open) {
            if (!album_viewer_open && !screenshots.empty()) {
                OpenScreenshotInViewer(selected_album_idx);
            }
        } else if (sheet_open) {
            ActivateSheetAction(selected_sheet_action);
        } else if (selected_dock_action >= 0) {
            ActivateSwitch2DockAction(selected_dock_action);
        } else {
            LaunchSelected();
        }
        return;
    case Qt::Key_X:
    case Qt::Key_Plus:
    case Qt::Key_I:
    case Qt::Key_Menu:
        if (album_open) {
            OpenScreenshotsFolder();
        } else if (!notice_open && !filtered_indices.empty()) {
            sheet_open = !sheet_open;
            selected_sheet_action = 0;
            update();
        }
        return;
    case Qt::Key_T:
        if (!album_open && !notice_open) {
            ToggleTheme();
        }
        return;
    case Qt::Key_F:
        if (!album_open && !notice_open) {
            ToggleFavoriteSelected();
        }
        return;
    case Qt::Key_BracketLeft:
    case Qt::Key_PageUp:
        if (!album_open && !notice_open) {
            CycleCategory(-1);
        }
        return;
    case Qt::Key_BracketRight:
    case Qt::Key_PageDown:
        if (!album_open && !notice_open) {
            CycleCategory(1);
        }
        return;
    default:
        QDialog::keyPressEvent(event);
    }
}

void QtHomeMenuDialog::mousePressEvent(QMouseEvent* event) {
    const QPointF pos = event->position();

    for (auto it = ui_targets.rbegin(); it != ui_targets.rend(); ++it) {
        if (!it->rect.contains(pos)) {
            continue;
        }
        const QString& act = it->action;
        if (notice_open && !act.startsWith(QStringLiteral("notice_"))) {
            continue;
        }
        if (album_open && !notice_open && !act.startsWith(QStringLiteral("album_"))) {
            continue;
        }
        if (sheet_open && !notice_open && !album_open &&
            !act.startsWith(QStringLiteral("sheet_"))) {
            continue;
        }

        if (act == QStringLiteral("notice_close")) {
            notice_open = false;
            update();
            return;
        }
        if (act == QStringLiteral("notice_configure")) {
            notice_open = false;
            update();
            emit ConfigureEmulatorRequested();
            return;
        }
        if (act == QStringLiteral("album_close")) {
            if (album_viewer_open) {
                album_viewer_open = false;
            } else {
                album_open = false;
            }
            update();
            return;
        }
        if (act == QStringLiteral("album_open_folder")) {
            OpenScreenshotsFolder();
            return;
        }
        if (act == QStringLiteral("album_prev")) {
            OpenScreenshotInViewer(selected_album_idx - 1);
            return;
        }
        if (act == QStringLiteral("album_next")) {
            OpenScreenshotInViewer(selected_album_idx + 1);
            return;
        }
        if (act == QStringLiteral("album_item") && it->index >= 0) {
            OpenScreenshotInViewer(it->index);
            return;
        }
        if (act == QStringLiteral("switch2_dock") && it->index >= 0 &&
            it->index < HomeMenuNavigation::Switch2DockActionCount) {
            selected_dock_action = it->index;
            last_dock_action = it->index;
            ActivateSwitch2DockAction(it->index);
            return;
        }
        if (act == QStringLiteral("profile")) {
            CycleUserProfile(it->index);
            return;
        }
        if (act == QStringLiteral("footer_ok")) {
            if (selected_dock_action >= 0) {
                ActivateSwitch2DockAction(selected_dock_action);
            }
            return;
        }
        if (act == QStringLiteral("footer_back")) {
            if (selected_dock_action >= 0 && !filtered_indices.empty()) {
                selected_dock_action = -1;
                update();
            }
            return;
        }
        if (act == QStringLiteral("start")) {
            LaunchSelected();
            return;
        }
        if (act == QStringLiteral("sheet_launch")) {
            selected_sheet_action = 0;
            ActivateSheetAction(selected_sheet_action);
            return;
        }
        if (act == QStringLiteral("sheet")) {
            if (!filtered_indices.empty()) {
                sheet_open = !sheet_open;
                selected_sheet_action = 0;
                update();
            }
            return;
        }
        if (act == QStringLiteral("sheet_close")) {
            sheet_open = false;
            update();
            return;
        }
        if (act == QStringLiteral("sheet_favorite") || act == QStringLiteral("sheet_saves") ||
            act == QStringLiteral("sheet_mods") || act == QStringLiteral("sheet_props")) {
            selected_sheet_action = act == QStringLiteral("sheet_favorite") ? 1
                                    : act == QStringLiteral("sheet_saves")  ? 2
                                    : act == QStringLiteral("sheet_mods")   ? 3
                                                                            : 4;
            ActivateSheetAction(selected_sheet_action);
            update();
            return;
        }
        if (act == QStringLiteral("exit")) {
            reject();
            return;
        }
    }

    if (notice_open) {
        notice_open = false;
        update();
        return;
    }
    if (album_open) {
        return;
    }
    if (sheet_open) {
        sheet_open = false;
        update();
        return;
    }

    for (auto it = tile_targets.rbegin(); it != tile_targets.rend(); ++it) {
        if (it->rect.contains(pos)) {
            selected_dock_action = -1;
            if (event->button() == Qt::RightButton) {
                selected_idx = it->index;
                ClampSelection();
                sheet_open = true;
                selected_sheet_action = 0;
                update();
                return;
            }
            if (selected_idx == it->index) {
                LaunchSelected();
            } else {
                selected_idx = it->index;
                ClampSelection();
                update();
            }
            return;
        }
    }
    QDialog::mousePressEvent(event);
}

void QtHomeMenuDialog::mouseMoveEvent(QMouseEvent* event) {
    const QPointF pos = event->position();
    QString next_action;
    int next_tile = -1;
    int next_dock = -1;

    for (auto it = ui_targets.rbegin(); it != ui_targets.rend(); ++it) {
        if (!it->rect.contains(pos)) {
            continue;
        }
        if (notice_open && !it->action.startsWith(QStringLiteral("notice_"))) {
            continue;
        }
        if (album_open && !notice_open && !it->action.startsWith(QStringLiteral("album_"))) {
            continue;
        }
        if (sheet_open && !notice_open && !album_open &&
            !it->action.startsWith(QStringLiteral("sheet_"))) {
            continue;
        }
        next_action = it->action;
        if (it->action == QStringLiteral("switch2_dock")) {
            next_dock = it->index;
        }
        break;
    }
    if (next_action.isEmpty() && !sheet_open && !album_open && !notice_open) {
        for (auto it = tile_targets.rbegin(); it != tile_targets.rend(); ++it) {
            if (it->rect.contains(pos)) {
                next_tile = it->index;
                break;
            }
        }
    }
    if (next_action != hovered_action || next_tile != hovered_tile_idx ||
        next_dock != hovered_dock_idx) {
        hovered_action = next_action;
        hovered_tile_idx = next_tile;
        hovered_dock_idx = next_dock;
        setCursor((!hovered_action.isEmpty() || hovered_tile_idx >= 0) ? Qt::PointingHandCursor
                                                                       : Qt::ArrowCursor);
        update();
    }
}

void QtHomeMenuDialog::mouseDoubleClickEvent(QMouseEvent* event) {
    if (sheet_open || album_open || notice_open) {
        return;
    }
    const QPointF pos = event->position();
    for (auto it = tile_targets.rbegin(); it != tile_targets.rend(); ++it) {
        if (it->rect.contains(pos)) {
            selected_dock_action = -1;
            selected_idx = it->index;
            ClampSelection();
            LaunchSelected();
            return;
        }
    }
}

void QtHomeMenuDialog::wheelEvent(QWheelEvent* event) {
    if (sheet_open || notice_open) {
        return;
    }
    const int delta = event->angleDelta().y() != 0 ? event->angleDelta().y() : event->angleDelta().x();
    if (delta == 0) {
        return;
    }
    if (album_open) {
        if (album_viewer_open) {
            MoveSelection(delta > 0 ? -1 : 1, 0);
        } else {
            MoveSelection(0, delta > 0 ? -1 : 1);
        }
        return;
    }
    if (filtered_indices.empty()) {
        return;
    }
    selected_dock_action = -1;
    MoveSelection(delta > 0 ? -1 : 1, 0);
}

void QtHomeMenuDialog::resizeEvent(QResizeEvent* event) {
    QDialog::resizeEvent(event);
    art_cache.clear();
    album_thumb_cache.clear();
    target_scroll_px = ComputeTargetScrollPx();
    scroll_px = target_scroll_px;
    update();
}
