// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <cmath>

#include <QApplication>
#include <QConicalGradient>
#include <QDateTime>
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
#include "core/launch_timestamp_cache.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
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
    /// Between a selected game and the ring around it.
    QColor ring_gap;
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
            .ring_gap = QColor(28, 28, 28),
        };
    }
    return {
        .bg = QColor(235, 235, 235),
        .empty_tile = QColor(246, 246, 246),
        .empty_tile_border = QColor(222, 224, 228),
        .dock_bg = QColor(244, 244, 244),
        .dock_shadow = QColor(0, 0, 0, 22),
        .dock_focus_fill = QColor(255, 255, 255),
        .surface = QColor(248, 248, 250),
        .surface_alt = QColor(234, 236, 240),
        .border = QColor(206, 210, 218),
        .text_primary = QColor(18, 18, 18),
        .text_secondary = QColor(102, 107, 116),
        .accent_text = QColor(24, 102, 214),
        .grey_icon = QColor(130, 130, 136),
        .profile_ring = QColor(255, 255, 255),
        .badge_bg = QColor(18, 18, 18),
        .badge_fg = QColor(244, 244, 244),
        .modal_scrim = QColor(24, 28, 34, 155),
        .ring_gap = QColor(255, 255, 255),
    };
}

/// Milliseconds for the focus ring's colors to go around once.
constexpr qint64 FocusRingPeriod = 2230;

/// Milliseconds for the ring to knock against the end of a row and come back.
constexpr qint64 BumpDuration = 170;

/// The colors around whatever has the focus: a game, a dock icon or a button. They turn around
/// its center with `phase`, in radians.
QConicalGradient MakeFocusRing(const QRectF& rect, double phase) {
    QConicalGradient ring(rect.center(), phase * 57.2957795);
    ring.setColorAt(0.0, QColor(201, 170, 234));
    ring.setColorAt(0.16, QColor(247, 211, 219));
    ring.setColorAt(0.32, QColor(233, 183, 223));
    ring.setColorAt(0.48, QColor(129, 118, 235));
    ring.setColorAt(0.64, QColor(112, 129, 240));
    ring.setColorAt(0.78, QColor(202, 250, 245));
    ring.setColorAt(0.90, QColor(27, 100, 238));
    ring.setColorAt(1.0, QColor(201, 170, 234));
    return ring;
}

QColor CompatColorForProgram(u64 program_id) {
    const auto status = QtCommon::Game::FindSatsumaCompat(program_id);
    if (!status) {
        return {};
    }
    return QColor(
        QString::fromLatin1(status->color.data(), static_cast<int>(status->color.size())));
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

/// The dock's ten pictures, drawn here. `slot` is centered on the button; a picture is about half
/// its width.
void PaintSwitch2DockIcon(QPainter& p, const QRectF& slot, int index, const Switch2Theme& tok) {
    const QPointF c = slot.center();
    const qreal s = slot.width() * 0.52;
    const auto at = [&](qreal x, qreal y) { return QPointF(c.x() + x * s, c.y() + y * s); };
    const auto pen = [&](const QColor& color) {
        return QPen(color, std::max<qreal>(1.4, s * 0.088), Qt::SolidLine, Qt::RoundCap,
                    Qt::RoundJoin);
    };

    p.save();
    p.setBrush(Qt::NoBrush);
    switch (index) {
    case 0: {
        // Online Play: a white globe on a red disc
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(226, 0, 26));
        p.drawEllipse(c, s * 0.91, s * 0.91);
        p.setPen(pen(Qt::white));
        p.setBrush(Qt::NoBrush);
        const qreal r = s * 0.46;
        p.drawEllipse(c, r, r);
        p.drawEllipse(c, r * 0.44, r);
        p.drawLine(at(-0.46, 0), at(0.46, 0));
        break;
    }
    case 1: {
        // Voice Chat: a square speech bubble with a C
        const QColor orange(243, 145, 27);
        p.setPen(pen(orange));
        QPainterPath bubble;
        bubble.moveTo(at(-0.50, -0.50));
        bubble.lineTo(at(0.50, -0.50));
        bubble.lineTo(at(0.50, 0.38));
        bubble.lineTo(at(-0.14, 0.38));
        bubble.lineTo(at(-0.34, 0.56));
        bubble.lineTo(at(-0.34, 0.38));
        bubble.lineTo(at(-0.50, 0.38));
        bubble.closeSubpath();
        p.drawPath(bubble);
        const qreal r = s * 0.20;
        const QPointF o = at(0.02, -0.06);
        p.drawArc(QRectF(o.x() - r, o.y() - r, r * 2, r * 2), 50 * 16, 260 * 16);
        break;
    }
    case 2: {
        // News: a folded newspaper
        const QColor green(86, 181, 20);
        p.setPen(pen(green));
        QPainterPath paper;
        paper.moveTo(at(-0.24, 0.50));
        paper.lineTo(at(-0.24, -0.50));
        paper.lineTo(at(0.52, -0.50));
        paper.lineTo(at(0.52, 0.38));
        paper.quadTo(at(0.52, 0.50), at(0.40, 0.50));
        paper.lineTo(at(-0.38, 0.50));
        paper.quadTo(at(-0.52, 0.50), at(-0.52, 0.36));
        paper.lineTo(at(-0.52, -0.06));
        paper.lineTo(at(-0.26, -0.06));
        p.drawPath(paper);
        for (const qreal y : {-0.22, 0.0, 0.22}) {
            p.drawLine(at(-0.02, y), at(0.30, y));
        }
        break;
    }
    case 3: {
        // Store: a shopping bag
        const QColor red(233, 62, 45);
        p.setPen(pen(red));
        QPainterPath bag;
        bag.moveTo(at(-0.40, -0.22));
        bag.lineTo(at(0.40, -0.22));
        bag.lineTo(at(0.52, 0.48));
        bag.lineTo(at(-0.52, 0.48));
        bag.closeSubpath();
        p.drawPath(bag);
        QPainterPath handle;
        handle.moveTo(at(-0.19, -0.06));
        handle.lineTo(at(-0.19, -0.34));
        handle.quadTo(at(-0.19, -0.52), at(0.0, -0.52));
        handle.quadTo(at(0.19, -0.52), at(0.19, -0.34));
        handle.lineTo(at(0.19, -0.06));
        p.drawPath(handle);
        break;
    }
    case 4: {
        // Album: two hills in a frame
        const QColor blue(58, 112, 229);
        p.setPen(pen(blue));
        p.drawRoundedRect(QRectF(at(-0.58, -0.42), at(0.58, 0.42)), s * 0.04, s * 0.04);
        QPainterPath hills;
        hills.moveTo(at(-0.36, 0.42));
        hills.cubicTo(at(-0.30, -0.30), at(-0.02, -0.30), at(0.04, 0.16));
        hills.cubicTo(at(0.12, -0.08), at(0.32, -0.02), at(0.36, 0.42));
        p.drawPath(hills);
        break;
    }
    case 5: {
        // Local Share: waves over an open box
        const QColor teal(41, 181, 196);
        p.setPen(pen(teal));
        QPainterPath box;
        box.moveTo(at(-0.40, -0.26));
        box.lineTo(at(-0.58, -0.26));
        box.lineTo(at(-0.58, 0.46));
        box.lineTo(at(0.58, 0.46));
        box.lineTo(at(0.58, -0.26));
        box.lineTo(at(0.40, -0.26));
        p.drawPath(box);
        const std::array<QPointF, 3> waves{{{0.22, -0.46}, {0.28, -0.24}, {0.34, -0.02}}};
        for (const QPointF& wave : waves) {
            QPainterPath arc;
            arc.moveTo(at(-wave.x(), wave.y()));
            arc.quadTo(at(0.0, wave.y() + 0.18), at(wave.x(), wave.y()));
            p.drawPath(arc);
        }
        break;
    }
    case 6: {
        // Controllers: one half of a controller, tilted
        p.translate(c);
        p.rotate(42.0);
        p.setPen(pen(tok.grey_icon));
        const qreal w = s * 0.26;
        const qreal h = s * 0.60;
        const qreal r = s * 0.25;
        const qreal k = s * 0.08;
        QPainterPath body;
        body.moveTo(-w + k, -h);
        body.lineTo(w - r, -h);
        body.quadTo(w, -h, w, -h + r);
        body.lineTo(w, h - r);
        body.quadTo(w, h, w - r, h);
        body.lineTo(-w + k, h);
        body.quadTo(-w, h, -w, h - k);
        body.lineTo(-w, -h + k);
        body.quadTo(-w, -h, -w + k, -h);
        p.drawPath(body);
        p.setBrush(tok.grey_icon);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(0.0, s * 0.18), s * 0.10, s * 0.10);
        const qreal d = s * 0.105;
        const qreal dot = s * 0.052;
        for (const QPointF& o : {QPointF(0, -d), QPointF(0, d), QPointF(-d, 0), QPointF(d, 0)}) {
            p.drawEllipse(QPointF(o.x(), o.y() - s * 0.24), dot, dot);
        }
        break;
    }
    case 7: {
        // Game Cards: a card with its arrow
        p.setPen(pen(tok.grey_icon));
        p.drawRoundedRect(QRectF(at(-0.40, -0.50), at(0.40, 0.50)), s * 0.05, s * 0.05);
        QPainterPath arrow;
        arrow.moveTo(at(-0.17, 0.22));
        arrow.lineTo(at(0.17, 0.22));
        arrow.lineTo(at(0.0, 0.37));
        arrow.closeSubpath();
        p.fillPath(arrow, tok.grey_icon);
        break;
    }
    case 8: {
        // System Settings: a cog of eight teeth
        QPen line = pen(tok.grey_icon);
        p.setPen(line);
        p.drawEllipse(c, s * 0.35, s * 0.35);
        line.setCapStyle(Qt::FlatCap);
        p.setPen(line);
        for (int k = 0; k < 8; ++k) {
            const double ang = k * (3.141592653589793 / 4.0);
            p.drawLine(at(std::cos(ang) * 0.37, std::sin(ang) * 0.37),
                       at(std::cos(ang) * 0.56, std::sin(ang) * 0.56));
        }
        break;
    }
    case 9: {
        // Sleep Mode: the power sign
        QPen line = pen(tok.grey_icon);
        line.setCapStyle(Qt::FlatCap);
        p.setPen(line);
        const qreal r = s * 0.43;
        const QPointF o = at(0.0, 0.04);
        p.drawArc(QRectF(o.x() - r, o.y() - r, r * 2.0, r * 2.0), 118 * 16, 304 * 16);
        p.drawLine(at(0.0, -0.50), at(0.0, 0.02));
        break;
    }
    default:
        break;
    }
    p.restore();
}

/// The game card in front of the selected game's name.
void PaintGameCardBadge(QPainter& p, const QRectF& rect, const QColor& color, const QColor& mark) {
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(rect, rect.width() * 0.09, rect.width() * 0.09);
    const qreal cx = rect.center().x();
    const qreal y = rect.top() + rect.height() * 0.70;
    QPainterPath arrow;
    arrow.moveTo(cx - rect.width() * 0.22, y);
    arrow.lineTo(cx + rect.width() * 0.22, y);
    arrow.lineTo(cx, y + rect.height() * 0.15);
    arrow.closeSubpath();
    p.fillPath(arrow, mark);
    p.restore();
}

void PaintButtonPill(QPainter& p, const QPointF& center, qreal radius, const QString& glyph,
                     const Switch2Theme& tok) {
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(tok.badge_bg);
    p.drawEllipse(center, radius, radius);
    p.setBrush(tok.badge_fg);
    if (glyph == QLatin1String("+")) {
        const qreal arm = radius * 0.58;
        const qreal half = radius * 0.14;
        p.drawRect(QRectF(center.x() - arm, center.y() - half, arm * 2.0, half * 2.0));
        p.drawRect(QRectF(center.x() - half, center.y() - arm, half * 2.0, arm * 2.0));
        p.restore();
        return;
    }
    QFont bf = p.font();
    bf.setPixelSize(std::max(9, static_cast<int>(radius * 1.35)));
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
        cue_stream =
            SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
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
    anim_timer->setTimerType(Qt::PreciseTimer);
    anim_timer->setInterval(16);
    connect(anim_timer, &QTimer::timeout, this, &QtHomeMenuDialog::UpdateAnimations);
    focus_clock.start();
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
    // Original cues synthesized here: a soft wooden tick for moving, a low knock at the end of
    // a row, a rising two-note bell for confirming and a falling one for going back. Each note is a
    // sine with a quieter octave partial, a 2 ms attack and an exponential decay, so nothing
    // clicks.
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
    case Cue::Edge:
        notes[note_count++] = {0.0, 220.0, 70.0, 0.090};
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
            samples[i] +=
                static_cast<float>(note.gain * envelope * (std::sin(w) + 0.28 * std::sin(2.0 * w)));
            used = std::max(used, i + 1);
        }
    }
    SDL_ClearAudioStream(cue_stream);
    SDL_PutAudioStreamData(cue_stream, samples.data(), static_cast<int>(used * sizeof(float)));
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
            const auto avatar_path = Common::FS::GetEdenPath(Common::FS::EdenPath::NANDDir) /
                                     fmt::format("system/save/8000000000000010/su/avators/{}.jpg",
                                                 uuid_opt->FormattedString());
            badge.avatar.load(QString::fromStdString(Common::FS::PathToUTF8String(avatar_path)));
        }
        if (badge.avatar.isNull()) {
            badge.avatar.loadFromData(
                Core::Constants::ACCOUNT_BACKUP_JPEG.data(),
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
    // The last game played comes first.
    std::sort(all_entries.begin(), all_entries.end(), [](const GameEntry& a, const GameEntry& b) {
        const s64 time_a = Core::LaunchTimestampCache::GetLaunchTimestamp(a.program_id);
        const s64 time_b = Core::LaunchTimestampCache::GetLaunchTimestamp(b.program_id);
        if (time_a != time_b) {
            return time_a > time_b;
        }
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

double QtHomeMenuDialog::UiScale() const {
    return std::min(width() / 1280.0, height() / 720.0);
}

QtHomeMenuDialog::RowMetrics QtHomeMenuDialog::Row() const {
    // A tile is a fifth of the screen's width, with a gap of about a twentieth of a tile.
    const double tile = std::clamp(std::min(width() * 0.2, height() * 0.3556), 112.0, 768.0);
    const double gap = tile * 0.055;
    return {
        .tile = tile,
        .step = tile + gap,
        .left = width() * 0.0844,
        .top = height() * 0.2771,
        .radius = tile * 0.05,
    };
}

double QtHomeMenuDialog::ComputeTargetScrollPx() const {
    if (filtered_indices.empty() || selected_idx <= 0) {
        return 0.0;
    }
    const RowMetrics m = Row();
    const double center_left = width() * 0.5 - m.tile * 0.5;
    return std::max(0.0, m.left + selected_idx * m.step - center_left);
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

int QtHomeMenuDialog::DockIndexBelowGame() const {
    const RowMetrics m = Row();
    const double x = m.left + selected_idx * m.step - target_scroll_px + m.tile * 0.5;
    int nearest = 0;
    for (int i = 1; i < HomeMenuNavigation::Switch2DockActionCount; ++i) {
        if (std::abs(DockButtonCenter(i).x() - x) < std::abs(DockButtonCenter(nearest).x() - x)) {
            nearest = i;
        }
    }
    return nearest;
}

void QtHomeMenuDialog::Bump(int delta_x, int delta_y) {
    PlayCue(Cue::Edge);
    bump = QPointF(delta_x, delta_y);
    bump_clock.start();
}

QPointF QtHomeMenuDialog::BumpOffset() const {
    if (!bump_clock.isValid() || bump_clock.elapsed() >= BumpDuration) {
        return {};
    }
    const double t = static_cast<double>(bump_clock.elapsed()) / BumpDuration;
    return bump * (std::sin(t * 3.14159265) * 7.0 * UiScale());
}

void QtHomeMenuDialog::MoveSelection(int delta_x, int delta_y) {
    if (notice_open) {
        return;
    }
    if (!album_open && !sheet_open) {
        // At the end of a row the ring knocks against the edge and stays where it was.
        const int count = static_cast<int>(filtered_indices.size());
        const bool in_dock = selected_dock_action >= 0;
        const int position = in_dock ? selected_dock_action : selected_idx;
        const int last = in_dock ? HomeMenuNavigation::Switch2DockActionCount - 1 : count - 1;
        const bool at_edge = delta_y != 0 ? (delta_y > 0) == in_dock
                                          : (delta_x < 0 ? position <= 0 : position >= last);
        if (at_edge) {
            Bump(delta_x, delta_y);
            return;
        }
    }
    PlayCue(Cue::Move);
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
        selected_dock_action = DockIndexBelowGame();
        update();
        return;
    }
    if (delta_y < 0 && selected_dock_action >= 0) {
        selected_dock_action = -1;
        update();
        return;
    }
    if (selected_dock_action >= 0) {
        selected_dock_action =
            HomeMenuNavigation::MoveSwitch2DockSelection(selected_dock_action, delta_x);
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
                         : (Settings::values.current_user.GetValue() + 1) % static_cast<s32>(count);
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
        notice_body = tr("Online play services are unavailable in Veshiru's HOME Menu.");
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
        notice_body = tr("The online store is not available in Veshiru's firmware-free HOME Menu.");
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
    // By the clock rather than by the tick, so the ring turns at the same speed on a busy PC.
    focus_phase =
        static_cast<double>(focus_clock.elapsed() % FocusRingPeriod) / FocusRingPeriod * 6.2831853;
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

void QtHomeMenuDialog::RefreshBattery() {
    constexpr qint64 Interval = 10000;
    if (battery_clock.isValid() && battery_clock.elapsed() < Interval) {
        return;
    }
    battery_clock.start();
    int percent = -1;
    const SDL_PowerState state = SDL_GetPowerInfo(nullptr, &percent);
    battery_charging = state == SDL_POWERSTATE_CHARGING || state == SDL_POWERSTATE_CHARGED;
    battery_percent = battery_charging || state == SDL_POWERSTATE_ON_BATTERY ? percent : -1;
}

void QtHomeMenuDialog::PaintTopBar(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    const qreal s = UiScale();
    const qreal center_y = height() * 0.1056;
    const qreal avatar_d = 54.0 * s;
    const qreal border = 3.0 * s;
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());

    // Top left: the profiles
    for (int i = 0; i < static_cast<int>(profiles.size()); ++i) {
        const QPointF center(width() * 0.0639 + i * 74.5 * s, center_y);
        const QRectF badge(center.x() - avatar_d * 0.5, center.y() - avatar_d * 0.5, avatar_d,
                           avatar_d);
        const QRectF rim = badge.adjusted(-border, -border, border, border);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, dark_theme ? 60 : 20));
        p.drawEllipse(rim.translated(0, 1.5 * s));
        p.setBrush(i == active_profile_pos ? tok.profile_ring : tok.border);
        p.drawEllipse(rim);
        if (!profiles[i].avatar.isNull()) {
            const int side = std::max(1, static_cast<int>(avatar_d + 0.5));
            const auto avatar = RoundedPixmap(profiles[i].avatar, side, side, side * 0.5, dpr);
            p.drawPixmap(badge, avatar, avatar.rect());
        }
        ui_targets.push_back({rim, i, QStringLiteral("profile")});
    }

    // Top right, laid out from the right: battery, charge, Wi-Fi, clock
    RefreshBattery();
    const QColor ink = tok.text_primary;
    QFont digits = font();
    digits.setPixelSize(std::max(13, static_cast<int>(27.0 * s)));
    digits.setLetterSpacing(QFont::AbsoluteSpacing, 1.2 * s);
    QFont small_letters = font();
    small_letters.setPixelSize(std::max(9, static_cast<int>(17.5 * s)));
    const qreal baseline = center_y + QFontMetricsF(digits).capHeight() * 0.5;

    qreal right = width() * 0.9614;
    const qreal bat_h = 19.0 * s;
    const qreal bat_w = 29.0 * s;
    const qreal nub = 3.5 * s;
    const QRectF bat(right - nub - bat_w, center_y - bat_h * 0.5, bat_w, bat_h);
    const qreal line = std::max(1.2, 2.2 * s);
    p.setPen(QPen(ink, line));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(bat.adjusted(line * 0.5, line * 0.5, -line * 0.5, -line * 0.5), 3.5 * s,
                      3.5 * s);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawRoundedRect(QRectF(bat.right(), center_y - bat_h * 0.19, nub, bat_h * 0.38), s, s);
    // A PC without a battery runs from the wall: always full.
    const int percent = battery_percent < 0 ? 100 : std::clamp(battery_percent, 0, 100);
    QRectF level = bat.adjusted(4.2 * s, 4.2 * s, -4.2 * s, -4.2 * s);
    level.setWidth(level.width() * std::max(6, percent) / 100.0);
    p.setBrush(battery_charging                                ? QColor(48, 214, 62)
               : battery_percent >= 0 && battery_percent <= 15 ? QColor(233, 62, 45)
                                                               : ink);
    p.drawRect(level);
    if (battery_charging) {
        const QPointF c = bat.center();
        QPainterPath bolt;
        bolt.moveTo(c.x() + bat_h * 0.10, c.y() - bat_h * 0.40);
        bolt.lineTo(c.x() - bat_h * 0.30, c.y() + bat_h * 0.08);
        bolt.lineTo(c.x() - bat_h * 0.02, c.y() + bat_h * 0.08);
        bolt.lineTo(c.x() - bat_h * 0.10, c.y() + bat_h * 0.40);
        bolt.lineTo(c.x() + bat_h * 0.30, c.y() - bat_h * 0.08);
        bolt.lineTo(c.x() + bat_h * 0.02, c.y() - bat_h * 0.08);
        bolt.closeSubpath();
        p.setPen(QPen(tok.bg, 1.6 * s));
        p.setBrush(ink);
        p.drawPath(bolt);
    }
    right = bat.left() - 16.0 * s;

    // A number with a smaller sign after it, on one baseline and ending at `right`.
    const auto draw_status = [&](const QString& number, const QString& sign) {
        const qreal sign_w = QFontMetricsF(small_letters).horizontalAdvance(sign);
        const qreal number_w = QFontMetricsF(digits).horizontalAdvance(number);
        p.setPen(ink);
        p.setFont(small_letters);
        p.drawText(QPointF(right - sign_w, baseline), sign);
        p.setFont(digits);
        p.drawText(QPointF(right - sign_w - number_w, baseline), number);
        right -= sign_w + number_w;
    };
    if (battery_percent >= 0) {
        draw_status(QString::number(percent), QStringLiteral("%"));
        right -= 19.0 * s;
    }

    const qreal wifi_w = 27.0 * s;
    const QPointF foot(right - wifi_w * 0.5, center_y + 9.0 * s);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(ink, std::max(1.4, 2.8 * s), Qt::SolidLine, Qt::FlatCap));
    for (const qreal radius : {17.6 * s, 11.2 * s}) {
        p.drawArc(QRectF(foot.x() - radius, foot.y() - radius, radius * 2, radius * 2), 45 * 16,
                  90 * 16);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    const qreal wedge = 6.4 * s;
    p.drawPie(QRectF(foot.x() - wedge, foot.y() - wedge, wedge * 2, wedge * 2), 45 * 16, 90 * 16);
    right -= wifi_w + 19.0 * s;

    const QTime now = QTime::currentTime();
    const bool use_12h = QLocale::system()
                             .timeFormat(QLocale::ShortFormat)
                             .contains(QStringLiteral("AP"), Qt::CaseInsensitive);
    if (use_12h) {
        // Qt only counts to 12 when the format itself holds AP.
        draw_status(now.toString(QStringLiteral("h:mm AP")).section(QLatin1Char(' '), 0, 0),
                    now.toString(QStringLiteral("AP")));
    } else {
        draw_status(now.toString(QStringLiteral("HH:mm")), QString{});
    }
}

void QtHomeMenuDialog::PaintTileRow(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    const qreal s = UiScale();
    const RowMetrics m = Row();

    const int game_count = static_cast<int>(filtered_indices.size());
    const int min_slots =
        std::max(6, static_cast<int>(std::ceil((width() - m.left + scroll_px) / m.step)) + 1);
    const int slot_count = std::max(game_count, min_slots);

    // The selected game's name, centered over its tile
    if (!filtered_indices.empty() && selected_dock_action < 0) {
        const auto& current = all_entries[filtered_indices[selected_idx]];
        QFont title_font = font();
        title_font.setPixelSize(std::max(13, static_cast<int>(24.0 * s)));
        p.setFont(title_font);
        const QFontMetricsF metrics(title_font);

        const qreal badge_w = 19.0 * s;
        const qreal badge_h = 23.5 * s;
        const qreal space = 9.0 * s;
        const qreal margin = 40.0 * s;
        const QString name =
            metrics.elidedText(current.title, Qt::ElideRight, width() * 0.62 - badge_w - space);
        const qreal total = badge_w + space + metrics.horizontalAdvance(name);
        const qreal tile_center = m.left + selected_idx * m.step - scroll_px + m.tile * 0.5;
        const qreal x = std::clamp(tile_center - total * 0.5, margin,
                                   std::max(margin, width() - total - margin));
        const qreal center_y = height() * 0.2326;
        PaintGameCardBadge(p, QRectF(x, center_y - badge_h * 0.5, badge_w, badge_h),
                           tok.accent_text, tok.bg);
        p.setPen(tok.accent_text);
        p.drawText(QPointF(x + badge_w + space, center_y + metrics.capHeight() * 0.5), name);
    }

    // Games, then empty places to the edge of the screen
    for (int i = 0; i < slot_count; ++i) {
        const double x = m.left + i * m.step - scroll_px;
        if (x + m.tile < -30.0 || x > width() + 30.0) {
            continue;
        }
        const QRectF tile(x, m.top, m.tile, m.tile);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, dark_theme ? 60 : 24));
        p.drawRoundedRect(tile.adjusted(0, 0, 0, 1.5 * s), m.radius, m.radius);
        if (i >= game_count) {
            p.setBrush(tok.empty_tile);
            p.drawRoundedRect(tile, m.radius, m.radius);
            continue;
        }

        const bool is_selected = i == selected_idx && selected_dock_action < 0;
        if (is_selected) {
            // A turning ring with a clear gap around the game
            const qreal gap = 4.3 * s;
            const qreal line = 4.0 * s;
            const QRectF outer = tile.adjusted(-gap, -gap, gap, gap).translated(BumpOffset());
            const QRectF ring_rect =
                outer.adjusted(-line * 0.5, -line * 0.5, line * 0.5, line * 0.5);
            const qreal ring_radius = m.radius + gap + line * 0.5;
            const QConicalGradient ring = MakeFocusRing(ring_rect, focus_phase);
            p.save();
            p.setOpacity(p.opacity() * (0.35 + 0.65 * select_lift));
            p.setBrush(tok.ring_gap);
            p.setPen(QPen(QBrush(ring), line));
            p.drawRoundedRect(ring_rect, ring_radius, ring_radius);
            p.restore();
        } else if (i == hovered_tile_idx) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(tok.border, 2.0 * s));
            p.drawRoundedRect(tile.adjusted(-2 * s, -2 * s, 2 * s, 2 * s), m.radius + 2 * s,
                              m.radius + 2 * s);
        }

        const auto art =
            GetArtForEntry(all_entries[filtered_indices[i]], static_cast<int>(m.tile + 0.5));
        p.drawPixmap(tile, art, art.rect());
        tile_targets.push_back({tile, i, QStringLiteral("tile")});
    }

    if (filtered_indices.empty()) {
        QFont empty_font = font();
        empty_font.setPixelSize(std::max(13, static_cast<int>(17.0 * s)));
        p.setFont(empty_font);
        p.setPen(tok.text_secondary);
        p.drawText(QRectF(m.left, m.top + m.tile + 12.0 * s, width() - m.left * 2.0, 28.0 * s),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   category == FilterCategory::All
                       ? tr("No games found. Add a game directory in Veshiru to show titles here.")
                       : tr("No titles match this filter. Press L / R or select Game Cards "
                            "to switch."));
    }
}

QRectF QtHomeMenuDialog::DockRect() const {
    const double h = std::min(height() * 0.129, width() * 0.0727);
    const double w = h * 8.975;
    return {(width() - w) * 0.5, height() * 0.7114, w, h};
}

QPointF QtHomeMenuDialog::DockButtonCenter(int index) const {
    // The first button is a disc of its own size, so it stands a little apart.
    const QRectF dock = DockRect();
    const double offset = index == 0 ? 0.0 : 0.985 + (index - 1) * 0.873;
    return {dock.left() + dock.height() * (0.503 + offset), dock.center().y()};
}

void QtHomeMenuDialog::PaintSwitch2Dock(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    const qreal s = UiScale();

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

    const QRectF dock = DockRect();
    p.setPen(Qt::NoPen);
    p.setBrush(tok.dock_bg);
    p.drawRoundedRect(dock, dock.height() * 0.5, dock.height() * 0.5);

    const int focused_idx = selected_dock_action >= 0 ? selected_dock_action : hovered_dock_idx;
    const qreal picture = dock.height() * 0.724;
    for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
        const QPointF center = DockButtonCenter(i);
        if (focused_idx == i) {
            const qreal line = dock.height() * 0.045;
            const qreal radius = dock.height() * 0.449 - line * 0.5;
            const QPointF ring_center = selected_dock_action == i ? center + BumpOffset() : center;
            const QRectF ring_rect(ring_center.x() - radius, ring_center.y() - radius, radius * 2,
                                   radius * 2);
            const QConicalGradient ring = MakeFocusRing(ring_rect, focus_phase);
            p.setBrush(tok.dock_focus_fill);
            p.setPen(QPen(QBrush(ring), line));
            p.drawEllipse(ring_rect);
        }
        PaintSwitch2DockIcon(
            p, QRectF(center.x() - picture * 0.5, center.y() - picture * 0.5, picture, picture), i,
            tok);
        const qreal reach = dock.height() * 0.43;
        ui_targets.push_back({QRectF(center.x() - reach, center.y() - reach, reach * 2, reach * 2),
                              i, QStringLiteral("switch2_dock")});
    }

    if (focused_idx >= 0 && focused_idx < static_cast<int>(labels.size())) {
        QFont label_font = font();
        label_font.setPixelSize(std::max(12, static_cast<int>(23.0 * s)));
        p.setFont(label_font);
        p.setPen(tok.accent_text);
        const QFontMetricsF metrics(label_font);
        const QString& text = labels[focused_idx];
        const qreal text_w = metrics.horizontalAdvance(text);
        const qreal center_y = height() * 0.870;
        p.drawText(QPointF(DockButtonCenter(focused_idx).x() - text_w * 0.5,
                           center_y + metrics.capHeight() * 0.5),
                   text);
    }
}

void QtHomeMenuDialog::PaintControllerStatus(QPainter& p, const QPointF& bottom_left) {
    // The controller player 1 holds, drawn as a silhouette: a pad, a pair, or the handheld itself.
    const auto tok = ThemeTokens(dark_theme);
    const qreal s = UiScale();
    const auto& hid = system.HIDCore();
    const auto* const player1 = hid.GetEmulatedController(Core::HID::NpadIdType::Player1);
    const auto* const handheld = hid.GetEmulatedController(Core::HID::NpadIdType::Handheld);
    const auto style = player1->GetNpadStyleIndex();
    const bool pad =
        style == Core::HID::NpadStyleIndex::Fullkey || style == Core::HID::NpadStyleIndex::GameCube;
    const bool pair = style == Core::HID::NpadStyleIndex::JoyconDual ||
                      style == Core::HID::NpadStyleIndex::JoyconLeft ||
                      style == Core::HID::NpadStyleIndex::JoyconRight;

    p.save();
    p.translate(bottom_left);
    p.scale(s, s);
    p.setPen(Qt::NoPen);
    const auto dot = [&](qreal x, qreal y, qreal r) { p.drawEllipse(QPointF(x, y), r, r); };
    const auto lights = [&](qreal x, qreal y, qreal dx, qreal dy) {
        for (int i = 0; i < 4; ++i) {
            p.setBrush(i == 0 ? QColor(45, 208, 8) : QColor(168, 168, 168));
            p.drawRect(QRectF(x + i * dx, y + i * dy, 7.5, 7.5));
        }
    };

    if (handheld->IsConnected() || (!pad && !pair)) {
        // 70 x 29: a screen between two dark grips
        QPainterPath body;
        body.addRoundedRect(QRectF(0, -29, 70, 29), 7, 7);
        QPainterPath screen;
        screen.addRect(QRectF(14, -26, 42, 23));
        p.fillPath(body.subtracted(screen), tok.text_primary);
        p.setBrush(tok.bg);
        dot(7, -20.5, 2.6);
        dot(63, -8.5, 2.6);
        for (const QPointF& o : {QPointF(0, -3), QPointF(0, 3), QPointF(-3, 0), QPointF(3, 0)}) {
            dot(7 + o.x(), -9.5 + o.y(), 1.3);
            dot(63 + o.x(), -19.5 + o.y(), 1.3);
        }
    } else if (pad) {
        // 45 x 32: a game pad with its lights above
        lights(3, -46, 11, 0);
        QPainterPath body;
        body.moveTo(9, -31);
        body.quadTo(22.5, -34, 36, -31);
        body.quadTo(40, -30, 41.5, -24);
        body.lineTo(45, -7);
        body.quadTo(46, 0, 40.5, 0);
        body.quadTo(37, 0, 35, -4.5);
        body.quadTo(33, -9.5, 29, -9.5);
        body.lineTo(16, -9.5);
        body.quadTo(12, -9.5, 10, -4.5);
        body.quadTo(8, 0, 4.5, 0);
        body.quadTo(-1, 0, 0, -7);
        body.lineTo(3.5, -24);
        body.quadTo(5, -30, 9, -31);
        p.fillPath(body, tok.text_primary);
        p.setBrush(tok.bg);
        dot(10.5, -22.5, 2.9);
        dot(28.5, -15.5, 2.9);
        p.drawRect(QRectF(13.5, -16.5, 7, 2.2));
        p.drawRect(QRectF(15.9, -18.9, 2.2, 7));
        for (const QPointF& o : {QPointF(0, -4), QPointF(0, 4), QPointF(-4, 0), QPointF(4, 0)}) {
            dot(34.5 + o.x(), -22.5 + o.y(), 1.5);
        }
    } else {
        // 58 x 44: the two halves, lights to their left
        lights(0, -42, 0, 11);
        for (const bool is_right : {false, true}) {
            const qreal x = is_right ? 38 : 16;
            const QRectF half(x, -44, 17, 44);
            QPainterPath body;
            const qreal r = 14;
            if (is_right) {
                body.moveTo(half.topLeft());
                body.lineTo(half.right() - r, half.top());
                body.quadTo(half.topRight(), QPointF(half.right(), half.top() + r));
                body.lineTo(half.right(), half.bottom() - r);
                body.quadTo(half.bottomRight(), QPointF(half.right() - r, half.bottom()));
                body.lineTo(half.bottomLeft());
            } else {
                body.moveTo(half.topRight());
                body.lineTo(half.left() + r, half.top());
                body.quadTo(half.topLeft(), QPointF(half.left(), half.top() + r));
                body.lineTo(half.left(), half.bottom() - r);
                body.quadTo(half.bottomLeft(), QPointF(half.left() + r, half.bottom()));
                body.lineTo(half.bottomRight());
            }
            body.closeSubpath();
            p.fillPath(body, tok.text_primary);
            p.setBrush(tok.bg);
            const qreal cx = half.center().x();
            dot(cx, is_right ? -17 : -31, 3.6);
            for (const QPointF& o :
                 {QPointF(0, -4.4), QPointF(0, 4.4), QPointF(-4.4, 0), QPointF(4.4, 0)}) {
                dot(cx + o.x(), (is_right ? -31 : -17) + o.y(), 1.8);
            }
        }
    }
    p.restore();
}

void QtHomeMenuDialog::PaintFooter(QPainter& p) {
    const auto tok = ThemeTokens(dark_theme);
    const qreal s = UiScale();
    const qreal center_y = height() * 0.9425;
    PaintControllerStatus(p, QPointF(width() * 0.0531, center_y + 19.0 * s));

    QFont hint_font = font();
    hint_font.setPixelSize(std::max(12, static_cast<int>(24.0 * s)));
    const QFontMetricsF metrics(hint_font);
    const qreal disc = 12.0 * s;
    qreal right = width() * 0.949;

    const auto draw_hint = [&](const QString& button, const QString& label,
                               const QString& action_name) {
        const qreal label_w = metrics.horizontalAdvance(label);
        const qreal left = right - label_w - 11.0 * s - disc * 2.0;
        PaintButtonPill(p, QPointF(left + disc, center_y), disc, button, tok);
        p.setFont(hint_font);
        p.setPen(tok.text_primary);
        p.drawText(QPointF(right - label_w, center_y + metrics.capHeight() * 0.5), label);
        ui_targets.push_back(
            {QRectF(left - 6, center_y - disc - 6, right - left + 12, disc * 2.0 + 12), -1,
             action_name});
        right = left - 30.0 * s;
    };

    if (selected_dock_action >= 0) {
        draw_hint(QStringLiteral("A"), tr("OK"), QStringLiteral("footer_ok"));
        draw_hint(QStringLiteral("+"), tr("Options"), QStringLiteral("sheet"));
    } else if (!filtered_indices.empty()) {
        draw_hint(QStringLiteral("A"), tr("OK"), QStringLiteral("start"));
        draw_hint(QStringLiteral("+"), tr("Options"), QStringLiteral("sheet"));
    } else {
        draw_hint(QStringLiteral("B"), tr("Close"), QStringLiteral("exit"));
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
            const QConicalGradient ring = MakeFocusRing(br, focus_phase);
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
    const QString count_text =
        screenshots.empty() ? tr("No screenshots") : tr("%1 screenshot(s)").arg(screenshots.size());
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
            const QSizeF scaled = QSizeF(full.size()).scaled(img_box.size(), Qt::KeepAspectRatio);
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
                const QConicalGradient ring = MakeFocusRing(card, focus_phase);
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
        PaintSwitch2DockIcon(p, QRectF(card.left() + 24, card.top() + 22, 42, 42), notice_dock_idx,
                             tok);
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

        const QConicalGradient ring = MakeFocusRing(ok_btn, focus_phase);
        p.setPen(QPen(QBrush(ring), 2.4));
        p.setBrush(tok.surface_alt);
        p.drawRoundedRect(ok_btn, 10, 10);
        p.setPen(tok.text_primary);
        p.drawText(ok_btn, Qt::AlignCenter, tr("OK"));
        ui_targets.push_back({ok_btn, -1, QStringLiteral("notice_close")});
    } else {
        const QRectF ok_btn(card.right() - 128, card.bottom() - 56, 102, 36);
        const QConicalGradient ring = MakeFocusRing(ok_btn, focus_phase);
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
    const int delta =
        event->angleDelta().y() != 0 ? event->angleDelta().y() : event->angleDelta().x();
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
