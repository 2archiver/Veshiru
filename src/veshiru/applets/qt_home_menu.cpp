// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QDateTime>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QSet>
#include <QTimer>
#include <QTransform>
#include <QWheelEvent>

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
#include "qt_common/util/boxart.h"
#include "veshiru/applets/home_menu_navigation.h"
#include "veshiru/applets/qt_home_menu.h"
#include "veshiru/util/controller_navigation.h"

namespace {

struct PaletteTokens {
    QColor bg_top;
    QColor bg_bottom;
    QColor bg_glow;
    QColor surface;
    QColor surface_alt;
    QColor border;
    QColor accent;
    QColor accent_secondary;
    QColor text_primary;
    QColor text_secondary;
    QColor ring_a;
    QColor ring_b;
    QColor floor_line;
};

PaletteTokens TokensForTheme(QtHomeMenuDialog::FlowTheme theme) {
    switch (theme) {
    case QtHomeMenuDialog::FlowTheme::SwitchDark:
        return {
            QColor(0x21, 0x22, 0x26),
            QColor(0x16, 0x17, 0x1b),
            QColor(0x00, 0xc3, 0xe3, 42),
            QColor(0x2c, 0x2e, 0x34),
            QColor(0x36, 0x38, 0x40),
            QColor(0x46, 0x49, 0x52),
            QColor(0x00, 0xc3, 0xe3),
            QColor(0x4f, 0xa8, 0xff),
            QColor(0xff, 0xff, 0xff),
            QColor(0xaa, 0xae, 0xb8),
            QColor(0x00, 0xc3, 0xe3),
            QColor(0x69, 0xe8, 0xff),
            QColor(0xff, 0xff, 0xff, 22),
        };
    case QtHomeMenuDialog::FlowTheme::SwitchLight:
        return {
            QColor(0xeb, 0xee, 0xf3),
            QColor(0xdc, 0xe1, 0xe9),
            QColor(0x00, 0x99, 0xcc, 32),
            QColor(0xff, 0xff, 0xff),
            QColor(0xf3, 0xf6, 0xfa),
            QColor(0xc5, 0xce, 0xd9),
            QColor(0x00, 0x8d, 0xc9),
            QColor(0x2e, 0x74, 0xda),
            QColor(0x1b, 0x22, 0x2c),
            QColor(0x5b, 0x67, 0x78),
            QColor(0x00, 0x9c, 0xd8),
            QColor(0x3b, 0xc5, 0xf2),
            QColor(0x1b, 0x22, 0x2c, 22),
        };
    case QtHomeMenuDialog::FlowTheme::VeshiruBlue:
    default:
        return {
            QColor(0x0a, 0x15, 0x26),
            QColor(0x06, 0x0d, 0x18),
            QColor(0x4f, 0xa8, 0xff, 55),
            QColor(0x0e, 0x21, 0x40),
            QColor(0x14, 0x30, 0x4f),
            QColor(0x27, 0x4c, 0x74),
            QColor(0x4f, 0xa8, 0xff),
            QColor(0x5f, 0xe1, 0xfa),
            QColor(0xed, 0xf6, 0xff),
            QColor(0x93, 0xab, 0xc6),
            QColor(0x4f, 0xa8, 0xff),
            QColor(0x5f, 0xe1, 0xfa),
            QColor(0x4f, 0xa8, 0xff, 34),
        };
    }
}

QString StyleLabel(QtHomeMenuDialog::FlowStyle style) {
    switch (style) {
    case QtHomeMenuDialog::FlowStyle::Home:
        return QtHomeMenuDialog::tr("HOME");
    case QtHomeMenuDialog::FlowStyle::Shelf:
        return QtHomeMenuDialog::tr("Shelf");
    case QtHomeMenuDialog::FlowStyle::Coverflow:
        return QtHomeMenuDialog::tr("Coverflow");
    case QtHomeMenuDialog::FlowStyle::Grid:
        return QtHomeMenuDialog::tr("Grid");
    case QtHomeMenuDialog::FlowStyle::Carousel:
        return QtHomeMenuDialog::tr("Carousel");
    }
    return QtHomeMenuDialog::tr("HOME");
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

} // namespace

QtHomeMenuDialog::QtHomeMenuDialog(Core::System& system_, GameListModel* model_, QWidget* parent,
                                   Presentation presentation_)
    : QDialog(parent), system{system_}, model{model_}, presentation{presentation_} {
    setObjectName(QStringLiteral("QtHomeMenuDialog"));
    setWindowTitle(presentation == Presentation::Switch2
                       ? tr("Veshiru HOME Menu (Switch 2-inspired)")
                       : tr("Veshiru HOME Menu (nx2-flow)"));
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint | Qt::WindowMinimizeButtonHint);
    resize(1220, 740);
    setMinimumSize(860, 540);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);

    const u32 saved_style = UISettings::values.nx2_flow_style.GetValue();
    style = saved_style <= static_cast<u32>(FlowStyle::Carousel)
                ? static_cast<FlowStyle>(saved_style)
                : FlowStyle::Home;
    const u32 saved_theme = UISettings::values.nx2_flow_theme.GetValue();
    theme = saved_theme <= static_cast<u32>(FlowTheme::SwitchLight)
                ? static_cast<FlowTheme>(saved_theme)
                : FlowTheme::VeshiruBlue;
    if (presentation == Presentation::Switch2) {
        style = FlowStyle::Home;
        theme = FlowTheme::SwitchDark;
    }

    controller_navigation = new ControllerNavigation(system.HIDCore(), this, true);
    connect(
        controller_navigation, &ControllerNavigation::TriggerKeyboardEvent, this,
        [this](Qt::Key key) {
            if (!isActiveWindow()) {
                return;
            }
            if (presentation == Presentation::Switch2 && key == Qt::Key_T) {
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
}

QtHomeMenuDialog::~QtHomeMenuDialog() {
    if (controller_navigation != nullptr) {
        controller_navigation->UnloadController();
    }
}

void QtHomeMenuDialog::RefreshProfileBadge() {
    const auto& pm = system.GetProfileManager();
    const s32 current_idx = Settings::values.current_user.GetValue();
    const auto uuid_opt = pm.GetUser(static_cast<std::size_t>(std::max(0, current_idx)));
    profile_name = tr("Player");
    QPixmap avatar;

    if (uuid_opt.has_value()) {
        Service::Account::ProfileBase base{};
        if (pm.GetProfileBase(*uuid_opt, base)) {
            const std::string utf8 = Common::StringFromFixedZeroTerminatedBuffer(
                std::string_view{reinterpret_cast<const char*>(base.username.data()),
                                 base.username.size()},
                base.username.size());
            if (!utf8.empty()) {
                profile_name = QString::fromStdString(utf8);
            }
        }
        const auto avatar_path =
            Common::FS::GetEdenPath(Common::FS::EdenPath::NANDDir) /
            fmt::format("system/save/8000000000000010/su/avators/{}.jpg",
                        uuid_opt->FormattedString());
        avatar.load(QString::fromStdString(Common::FS::PathToUTF8String(avatar_path)));
    }
    if (avatar.isNull()) {
        avatar.loadFromData(Core::Constants::ACCOUNT_BACKUP_JPEG.data(),
                            static_cast<u32>(Core::Constants::ACCOUNT_BACKUP_JPEG.size()));
    }
    profile_avatar = avatar;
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

void QtHomeMenuDialog::ClampSelection() {
    if (filtered_indices.empty()) {
        selected_idx = 0;
        target_scroll_pos = 0.0;
        scroll_pos = 0.0;
        sheet_open = false;
        return;
    }
    selected_idx = std::clamp(selected_idx, 0, static_cast<int>(filtered_indices.size()) - 1);
    target_scroll_pos = static_cast<double>(selected_idx);
}

void QtHomeMenuDialog::MoveSelection(int delta_x, int delta_y) {
    if (sheet_open) {
        selected_sheet_action =
            HomeMenuNavigation::MoveSheetSelection(selected_sheet_action, delta_x + delta_y);
        update();
        return;
    }
    if (presentation == Presentation::Switch2) {
        if (delta_y > 0) {
            selected_dock_action = std::max(selected_dock_action, 0);
        } else if (delta_y < 0 && !filtered_indices.empty() && selected_dock_action >= 0) {
            selected_dock_action = -1;
            update();
            return;
        } else if (selected_dock_action >= 0) {
            selected_dock_action =
                HomeMenuNavigation::MoveSwitch2DockSelection(selected_dock_action, delta_x);
        }
        if (selected_dock_action >= 0) {
            update();
            return;
        }
    }
    if (filtered_indices.empty()) {
        return;
    }
    const int count = static_cast<int>(filtered_indices.size());
    if (style == FlowStyle::Grid) {
        const int cols = std::max(2, (width() - 120) / 195);
        int next = selected_idx + delta_x + delta_y * cols;
        selected_idx = std::clamp(next, 0, count - 1);
        const int row = selected_idx / cols;
        target_scroll_pos = static_cast<double>(row);
    } else {
        int next = selected_idx + delta_x + delta_y;
        if (next < 0) {
            next = 0;
        } else if (next >= count) {
            next = count - 1;
        }
        selected_idx = next;
        target_scroll_pos = static_cast<double>(selected_idx);
    }
    update();
}

void QtHomeMenuDialog::CycleStyle() {
    const u32 next = (static_cast<u32>(style) + 1U) % 5U;
    style = static_cast<FlowStyle>(next);
    UISettings::values.nx2_flow_style = next;
    art_cache.clear();
    if (style == FlowStyle::Grid) {
        const int cols = std::max(2, (width() - 120) / 195);
        target_scroll_pos = static_cast<double>(selected_idx / cols);
    } else {
        target_scroll_pos = static_cast<double>(selected_idx);
    }
    scroll_pos = target_scroll_pos;
    update();
}

void QtHomeMenuDialog::CycleTheme() {
    const u32 next = (static_cast<u32>(theme) + 1U) % 3U;
    theme = static_cast<FlowTheme>(next);
    UISettings::values.nx2_flow_theme = next;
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

void QtHomeMenuDialog::CycleUserProfile() {
    const std::size_t count = system.GetProfileManager().GetUserCount();
    if (count <= 1) {
        return;
    }
    const s32 next = (Settings::values.current_user.GetValue() + 1) % static_cast<s32>(count);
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

void QtHomeMenuDialog::ActivateSwitch2DockAction() {
    switch (selected_dock_action) {
    case 0:
        if (!filtered_indices.empty()) {
            sheet_open = true;
            selected_sheet_action = 0;
            update();
        }
        break;
    case 1:
        CycleCategory(1);
        break;
    case 2:
        ToggleFavoriteSelected();
        break;
    case 3:
        emit ConfigureEmulatorRequested();
        break;
    case 4:
        reject();
        break;
    default:
        break;
    }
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

QPixmap QtHomeMenuDialog::GetArtForEntry(const GameEntry& entry, int target_size,
                                         bool prefer_boxart) {
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
    const QString cache_key = QStringLiteral("%1_%2_%3")
                                  .arg(entry.file_path)
                                  .arg(target_size)
                                  .arg(prefer_boxart ? 1 : 0);
    if (const auto it = art_cache.constFind(cache_key); it != art_cache.constEnd()) {
        return it.value();
    }

    QPixmap raw;
    if (prefer_boxart && entry.program_id != 0) {
        const std::string slug =
            QtCommon::Boxart::GetSlug(entry.program_id, entry.title.toStdString());
        const auto cover = QtCommon::Boxart::FindCover(entry.program_id, slug);
        if (!cover.empty()) {
            raw.loadFromData(cover.data(), static_cast<uint>(cover.size()));
        }
    }
    if (raw.isNull() && !entry.raw_icon_bytes.isEmpty()) {
        raw.loadFromData(entry.raw_icon_bytes);
    }

    QPixmap formatted;
    if (!raw.isNull()) {
        const int w = target_size;
        const int h = prefer_boxart ? static_cast<int>(target_size * 1.35) : target_size;
        formatted = RoundedPixmap(raw, w, h, prefer_boxart ? 12.0 : 18.0, dpr);
    } else {
        formatted = GetDefaultIcon(static_cast<u32>(target_size));
    }

    art_cache.insert(cache_key, formatted);
    return formatted;
}

void QtHomeMenuDialog::UpdateAnimations() {
    focus_phase += 0.06;
    if (focus_phase > 6.2831853) {
        focus_phase -= 6.2831853;
    }

    bool dirty = false;
    const double diff = target_scroll_pos - scroll_pos;
    if (std::abs(diff) > 0.001) {
        scroll_pos += diff * 0.24;
        dirty = true;
    } else if (scroll_pos != target_scroll_pos) {
        scroll_pos = target_scroll_pos;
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

    if (style == FlowStyle::Home || dirty) {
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

    if (presentation == Presentation::Switch2) {
        PaintSwitch2Home(p);
        if (sheet_anim > 0.01 && !filtered_indices.empty()) {
            PaintGameSheet(p);
        }
        return;
    }

    PaintBackground(p);
    PaintTopBar(p);
    PaintCategoryPills(p);

    if (filtered_indices.empty()) {
        PaintEmptyState(p);
    } else {
        switch (style) {
        case FlowStyle::Home:
            PaintHomeStyle(p);
            break;
        case FlowStyle::Shelf:
            PaintShelfOrCoverflowStyle(p, false);
            break;
        case FlowStyle::Coverflow:
            PaintShelfOrCoverflowStyle(p, true);
            break;
        case FlowStyle::Grid:
            PaintGridStyle(p);
            break;
        case FlowStyle::Carousel:
            PaintCarouselStyle(p);
            break;
        }
    }

    PaintBottomDock(p);

    if (sheet_anim > 0.01 && !filtered_indices.empty()) {
        PaintGameSheet(p);
    }
}

void QtHomeMenuDialog::PaintSwitch2Home(QPainter& p) {
    p.fillRect(rect(), QColor(25, 25, 25));

    const QRectF profile(45, 34, 48, 48);
    if (!profile_avatar.isNull()) {
        const auto avatar = RoundedPixmap(profile_avatar, 48, 48, 24, devicePixelRatioF());
        p.drawPixmap(profile, avatar, avatar.rect());
    } else {
        p.setBrush(QColor(75, 75, 75));
        p.setPen(Qt::NoPen);
        p.drawEllipse(profile);
    }
    ui_targets.push_back({profile, -1, QStringLiteral("profile")});

    QFont clock = font();
    clock.setPixelSize(21);
    clock.setWeight(QFont::DemiBold);
    p.setFont(clock);
    p.setPen(QColor(235, 235, 235));
    p.drawText(QRectF(width() - 180, 35, 135, 35), Qt::AlignRight | Qt::AlignVCenter,
               QTime::currentTime().toString(QStringLiteral("HH:mm")));

    const int tile_size =
        std::clamp(static_cast<int>(std::min(width() / 5.1, height() * 0.36)), 120, 300);
    const double step = tile_size + 14.0;
    const double row_y = height() * 0.29;
    const double center_x = width() * 0.5;
    if (!filtered_indices.empty()) {
        const auto& current = all_entries[filtered_indices[selected_idx]];
        QFont title = font();
        title.setPixelSize(22);
        title.setWeight(QFont::DemiBold);
        p.setFont(title);
        p.setPen(QColor(75, 199, 233));
        p.drawText(QRectF(50, row_y - 50, width() - 100, 35), Qt::AlignCenter,
                   p.fontMetrics().elidedText(current.title, Qt::ElideRight, width() - 120));
        for (int i = 0; i < static_cast<int>(filtered_indices.size()); ++i) {
            const double x =
                center_x + (static_cast<double>(i) - scroll_pos) * step - tile_size / 2.0;
            if (x + tile_size < 0 || x > width()) {
                continue;
            }
            const QRectF tile(x, row_y, tile_size, tile_size);
            const auto art = GetArtForEntry(all_entries[filtered_indices[i]], tile_size, false);
            p.drawPixmap(tile, art, art.rect());
            if (i == selected_idx && selected_dock_action < 0) {
                QLinearGradient ring(tile.topLeft(), tile.bottomRight());
                ring.setColorAt(0.0, QColor(131, 207, 255));
                ring.setColorAt(0.48, QColor(222, 161, 227));
                ring.setColorAt(1.0, QColor(43, 119, 248));
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QBrush(ring), 4));
                p.drawRoundedRect(tile.adjusted(-5, -5, 5, 5), 16, 16);
            }
            tile_targets.push_back({tile, i, {}});
        }
    } else {
        QFont empty = font();
        empty.setPixelSize(20);
        p.setFont(empty);
        p.setPen(QColor(185, 185, 185));
        p.drawText(QRectF(45, row_y, width() - 90, tile_size), Qt::AlignCenter,
                   tr("No games in this view. Add a game directory or change the filter."));
    }
    PaintSwitch2Dock(p);
}

void QtHomeMenuDialog::PaintSwitch2Dock(QPainter& p) {
    struct DockItem {
        QString glyph;
        QString name;
        QColor color;
    };
    const std::array<DockItem, HomeMenuNavigation::Switch2DockActionCount> items{{
        {QStringLiteral("≡"), tr("Game options"), QColor(243, 143, 89)},
        {QStringLiteral("▦"), tr("Change filter"), QColor(93, 195, 127)},
        {QStringLiteral("★"), tr("Favorite"), QColor(235, 198, 98)},
        {QStringLiteral("⚙"), tr("Settings"), QColor(186, 190, 198)},
        {QStringLiteral("⏻"), tr("Exit"), QColor(186, 190, 198)},
    }};
    const double diameter = 48.0;
    const double spacing = 28.0;
    const double dock_w = items.size() * diameter + (items.size() - 1) * spacing + 42.0;
    const QRectF dock((width() - dock_w) / 2, height() * 0.72, dock_w, 76);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(44, 44, 44));
    p.drawRoundedRect(dock, 38, 38);
    QFont glyph_font = font();
    glyph_font.setPixelSize(27);
    p.setFont(glyph_font);
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        const QRectF button(dock.left() + 21 + i * (diameter + spacing), dock.top() + 14, diameter,
                            diameter);
        if (selected_dock_action == i) {
            p.setBrush(QColor(64, 64, 64));
            p.setPen(QPen(QColor(95, 200, 235), 2));
            p.drawEllipse(button);
        }
        p.setPen(items[i].color);
        p.drawText(button, Qt::AlignCenter, items[i].glyph);
        ui_targets.push_back({button, i, QStringLiteral("switch2_dock")});
    }
    QFont footer = font();
    footer.setPixelSize(14);
    p.setFont(footer);
    p.setPen(QColor(225, 225, 225));
    const QString hint = selected_dock_action >= 0 ? items[selected_dock_action].name
                                                   : tr("+ Options     A Select     B Back");
    p.drawText(QRectF(35, height() - 45, width() - 70, 25), Qt::AlignRight | Qt::AlignVCenter,
               hint);
}

void QtHomeMenuDialog::PaintBackground(QPainter& p) {
    const auto tok = TokensForTheme(theme);
    QLinearGradient bg(0, 0, 0, height());
    bg.setColorAt(0.0, tok.bg_top);
    bg.setColorAt(1.0, tok.bg_bottom);
    p.fillRect(rect(), bg);

    QRadialGradient glow(width() * 0.5, height() * 0.36, std::max(width(), height()) * 0.55);
    glow.setColorAt(0.0, tok.bg_glow);
    glow.setColorAt(1.0, Qt::transparent);
    p.fillRect(rect(), glow);
}

void QtHomeMenuDialog::PaintTopBar(QPainter& p) {
    const auto tok = TokensForTheme(theme);
    const int margin = 32;

    // Profile pill (top-left, Switch 1 style)
    const QRectF profile_rect(margin, 20, 220, 44);
    p.setPen(QPen(hovered_action == QStringLiteral("profile") ? tok.accent : tok.border, 1.2));
    p.setBrush(tok.surface);
    p.drawRoundedRect(profile_rect, 22, 22);

    if (!profile_avatar.isNull()) {
        const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
        const QPixmap circ = RoundedPixmap(profile_avatar, 32, 32, 16, dpr);
        p.drawPixmap(QRectF(profile_rect.left() + 6, profile_rect.top() + 6, 32, 32), circ,
                     circ.rect());
    }
    QFont pf = font();
    pf.setPixelSize(14);
    pf.setWeight(QFont::DemiBold);
    p.setFont(pf);
    p.setPen(tok.text_primary);
    p.drawText(QRectF(profile_rect.left() + 46, profile_rect.top(), profile_rect.width() - 56, 44),
               Qt::AlignVCenter | Qt::AlignLeft,
               p.fontMetrics().elidedText(profile_name, Qt::ElideRight, 160));
    ui_targets.push_back({profile_rect, -1, QStringLiteral("profile")});

    // Top-right status cluster: counter + style badge + clock + battery pill
    const QString clock_str = QTime::currentTime().toString(QStringLiteral("HH:mm"));
    QFont cf = font();
    cf.setPixelSize(18);
    cf.setWeight(QFont::DemiBold);
    p.setFont(cf);
    p.setPen(tok.text_primary);
    const QRectF clock_rect(width() - margin - 130, 20, 72, 44);
    p.drawText(clock_rect, Qt::AlignVCenter | Qt::AlignRight, clock_str);

    // Battery icon
    const QRectF bat_body(width() - margin - 46, 33, 32, 18);
    p.setPen(QPen(tok.text_primary, 1.6));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(bat_body, 3, 3);
    p.setBrush(tok.text_primary);
    p.setPen(Qt::NoPen);
    p.drawRect(QRectF(bat_body.right() + 1, bat_body.top() + 5, 3, 8));
    p.setBrush(tok.accent_secondary);
    p.drawRoundedRect(bat_body.adjusted(3, 3, -3, -3), 1.5, 1.5);

    // Style & count chip next to clock
    QFont sf = font();
    sf.setPixelSize(12);
    sf.setWeight(QFont::DemiBold);
    p.setFont(sf);
    const QString meta = filtered_indices.empty()
                             ? tr("%1 · 0 games").arg(StyleLabel(style))
                             : tr("%1 · %2 / %3")
                                   .arg(StyleLabel(style))
                                   .arg(selected_idx + 1)
                                   .arg(filtered_indices.size());
    const int meta_w = p.fontMetrics().horizontalAdvance(meta) + 24;
    const QRectF meta_rect(clock_rect.left() - meta_w - 14, 26, meta_w, 32);
    p.setPen(QPen(tok.border, 1));
    p.setBrush(tok.surface);
    p.drawRoundedRect(meta_rect, 16, 16);
    p.setPen(tok.text_secondary);
    p.drawText(meta_rect, Qt::AlignCenter, meta);
    ui_targets.push_back({meta_rect, -1, QStringLiteral("style")});
}

void QtHomeMenuDialog::PaintCategoryPills(QPainter& p) {
    const auto tok = TokensForTheme(theme);
    struct Pill {
        FilterCategory cat;
        QString label;
        QString action;
    };
    const std::array<Pill, 4> pills{{
        {FilterCategory::All, tr("All"), QStringLiteral("cat_all")},
        {FilterCategory::Switch2, tr("Switch 2"), QStringLiteral("cat_sw2")},
        {FilterCategory::Switch1, tr("Switch 1"), QStringLiteral("cat_sw1")},
        {FilterCategory::Favorites, tr("Favorites"), QStringLiteral("cat_fav")},
    }};

    QFont f = font();
    f.setPixelSize(13);
    f.setWeight(QFont::DemiBold);
    p.setFont(f);

    double total_w = 0.0;
    std::array<double, 4> widths{};
    for (size_t i = 0; i < pills.size(); ++i) {
        widths[i] = p.fontMetrics().horizontalAdvance(pills[i].label) + 28.0;
        total_w += widths[i];
    }
    total_w += 10.0 * 3.0;

    double x = (width() - total_w) * 0.5;
    const double y = 26.0;
    for (size_t i = 0; i < pills.size(); ++i) {
        const QRectF r(x, y, widths[i], 32);
        const bool active = category == pills[i].cat;
        const bool hovered = hovered_action == pills[i].action;
        p.setPen(QPen(active ? tok.accent : (hovered ? tok.accent_secondary : tok.border),
                      active ? 1.6 : 1.0));
        p.setBrush(active ? QColor(tok.accent.red(), tok.accent.green(), tok.accent.blue(), 42)
                          : tok.surface);
        p.drawRoundedRect(r, 16, 16);
        p.setPen(active ? tok.text_primary : tok.text_secondary);
        p.drawText(r, Qt::AlignCenter, pills[i].label);
        ui_targets.push_back({r, static_cast<int>(i), pills[i].action});
        x += widths[i] + 10.0;
    }
}

void QtHomeMenuDialog::PaintHomeStyle(QPainter& p) {
    const auto tok = TokensForTheme(theme);
    const int tile_size = std::clamp(width() / 6, 152, 208);
    const int gap = 22;
    const int step = tile_size + gap;
    const double center_x = width() * 0.5;
    const double row_y = height() * 0.45 - tile_size * 0.5;
    const int count = static_cast<int>(filtered_indices.size());

    // Floating title above the selected tile (Switch 1 HOME Menu signature)
    const auto& active_entry = all_entries[filtered_indices[selected_idx]];
    QFont tf = font();
    tf.setPixelSize(26);
    tf.setWeight(QFont::Bold);
    p.setFont(tf);
    p.setPen(tok.accent_secondary);
    const QRectF title_rect(48, row_y - 68, width() - 96, 36);
    p.drawText(title_rect, Qt::AlignCenter,
               p.fontMetrics().elidedText(active_entry.title, Qt::ElideRight, width() - 120));

    QFont subf = font();
    subf.setPixelSize(13);
    p.setFont(subf);
    p.setPen(tok.text_secondary);
    QStringList subtitle_parts;
    if (!active_entry.version.isEmpty()) {
        subtitle_parts << tr("v%1").arg(active_entry.version);
    }
    if (!active_entry.file_type.isEmpty()) {
        subtitle_parts << active_entry.file_type;
    }
    if (!active_entry.play_time_text.isEmpty()) {
        subtitle_parts << active_entry.play_time_text;
    }
    p.drawText(QRectF(48, row_y - 32, width() - 96, 22), Qt::AlignCenter,
               subtitle_parts.join(QStringLiteral("  ·  ")));

    for (int i = 0; i < count; ++i) {
        const double offset = static_cast<double>(i) - scroll_pos;
        const double x = center_x + offset * step - tile_size * 0.5;
        if (x + tile_size < -80 || x > width() + 80) {
            continue;
        }
        const bool is_selected = (i == selected_idx);
        const bool is_hovered = (i == hovered_tile_idx);
        const double scale = is_selected ? 1.06 : (is_hovered ? 1.02 : 0.96);
        const double w = tile_size * scale;
        const double h = tile_size * scale;
        const QRectF rect(x + (tile_size - w) * 0.5, row_y + (tile_size - h) * 0.5, w, h);

        // Soft drop shadow
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, is_selected ? 110 : 65));
        p.drawRoundedRect(rect.translated(0, is_selected ? 10 : 6), 20, 20);

        // Tile frame
        p.setBrush(tok.surface);
        p.setPen(QPen(tok.border, 1.5));
        p.drawRoundedRect(rect, 18, 18);

        const QPixmap art = GetArtForEntry(all_entries[filtered_indices[i]],
                                           static_cast<int>(w) - 8, false);
        const QRectF inner = rect.adjusted(4, 4, -4, -4);
        p.drawPixmap(inner, art, art.rect());

        // Top badges (SW2 + Favorite + Compat)
        const auto& e = all_entries[filtered_indices[i]];
        if (e.is_switch2) {
            const QRectF badge(inner.left() + 8, inner.top() + 8, 38, 20);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x0a, 0x15, 0x26, 210));
            p.drawRoundedRect(badge, 6, 6);
            QFont bf = font();
            bf.setPixelSize(10);
            bf.setWeight(QFont::Bold);
            p.setFont(bf);
            p.setPen(tok.accent_secondary);
            p.drawText(badge, Qt::AlignCenter, QStringLiteral("SW2"));
        }
        if (e.is_favorite) {
            const QRectF star_rect(inner.right() - 26, inner.top() + 8, 18, 18);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x0a, 0x15, 0x26, 200));
            p.drawEllipse(star_rect);
            p.setPen(QColor(0xff, 0xd1, 0x5c));
            p.drawText(star_rect, Qt::AlignCenter, QStringLiteral("★"));
        }
        if (e.compat_color.isValid()) {
            p.setPen(QPen(QColor(0x0a, 0x15, 0x26), 1.5));
            p.setBrush(e.compat_color);
            p.drawEllipse(QPointF(inner.right() - 14, inner.bottom() - 14), 6, 6);
        }

        // Animated Switch 1 cyan/blue focus ring
        if (is_selected) {
            const double pulse = 0.5 + 0.5 * std::sin(focus_phase);
            QColor ring_color(
                static_cast<int>(tok.ring_a.red() * (1.0 - pulse) + tok.ring_b.red() * pulse),
                static_cast<int>(tok.ring_a.green() * (1.0 - pulse) + tok.ring_b.green() * pulse),
                static_cast<int>(tok.ring_a.blue() * (1.0 - pulse) + tok.ring_b.blue() * pulse));
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(ring_color.red(), ring_color.green(), ring_color.blue(), 65), 8));
            p.drawRoundedRect(rect.adjusted(-4, -4, 4, 4), 22, 22);
            p.setPen(QPen(ring_color, 3.2));
            p.drawRoundedRect(rect.adjusted(-2, -2, 2, 2), 20, 20);
        }

        tile_targets.push_back({rect, i, QStringLiteral("tile")});
    }
}

void QtHomeMenuDialog::PaintShelfOrCoverflowStyle(QPainter& p, bool coverflow) {
    const auto tok = TokensForTheme(theme);
    const int cover_w = std::clamp(width() / 7, 136, 185);
    const int cover_h = static_cast<int>(cover_w * 1.35);
    const double center_x = width() * 0.5;
    const double floor_y = height() * 0.58;
    const int count = static_cast<int>(filtered_indices.size());

    // Reflective shelf floor
    QLinearGradient floor_grad(0, floor_y, 0, height() - 100);
    floor_grad.setColorAt(0.0, tok.floor_line);
    floor_grad.setColorAt(1.0, Qt::transparent);
    p.fillRect(QRectF(0, floor_y, width(), height() - floor_y - 100), floor_grad);

    // Draw outer-to-inner so the center cover overlaps cleanly
    std::vector<int> order(count);
    for (int i = 0; i < count; ++i) {
        order[i] = i;
    }
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        return std::abs(a - scroll_pos) > std::abs(b - scroll_pos);
    });

    for (int i : order) {
        const double dist = static_cast<double>(i) - scroll_pos;
        if (std::abs(dist) > 5.5) {
            continue;
        }
        const double abs_d = std::abs(dist);
        const double scale = std::max(0.66, 1.0 - abs_d * 0.085);
        const double spacing = coverflow ? (cover_w * 0.72) : (cover_w * 0.96);
        const double x_shift = dist * spacing + (coverflow && abs_d > 0.01 ? (dist > 0 ? 48.0 : -48.0) : 0.0);

        const double w = cover_w * scale;
        const double h = cover_h * scale;
        const double cx = center_x + x_shift;
        const double top = floor_y - h;
        const QRectF rect(cx - w * 0.5, top, w, h);

        const QPixmap art = GetArtForEntry(all_entries[filtered_indices[i]], cover_w, true);

        p.save();
        QTransform xf;
        xf.translate(cx, floor_y - h * 0.5);
        if (coverflow && abs_d > 0.08) {
            xf.rotate(dist > 0 ? -18.0 : 18.0, Qt::YAxis);
        } else if (!coverflow && abs_d > 0.08) {
            xf.rotate(dist > 0 ? -8.0 : 8.0, Qt::YAxis);
        }
        p.setTransform(xf);
        const QRectF local_rect(-w * 0.5, -h * 0.5, w, h);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 90));
        p.drawRoundedRect(local_rect.translated(0, 8), 12, 12);
        p.drawPixmap(local_rect, art, art.rect());
        if (i == selected_idx) {
            p.setPen(QPen(tok.accent_secondary, 3.0));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(local_rect.adjusted(-2, -2, 2, 2), 14, 14);
        } else {
            p.setPen(QPen(tok.border, 1.0));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(local_rect, 12, 12);
        }
        p.restore();

        tile_targets.push_back({rect, i, QStringLiteral("tile")});
    }

    // Selected game title below the floor line
    const auto& active = all_entries[filtered_indices[selected_idx]];
    QFont tf = font();
    tf.setPixelSize(24);
    tf.setWeight(QFont::Bold);
    p.setFont(tf);
    p.setPen(tok.text_primary);
    p.drawText(QRectF(48, floor_y + 18, width() - 96, 36), Qt::AlignCenter,
               p.fontMetrics().elidedText(active.title, Qt::ElideRight, width() - 120));
}

void QtHomeMenuDialog::PaintGridStyle(QPainter& p) {
    const auto tok = TokensForTheme(theme);
    const int cols = std::max(2, (width() - 120) / 195);
    const int card_w = 160;
    const int card_h = 236;
    const int gap_x = 24;
    const int gap_y = 22;
    const double grid_w = cols * card_w + (cols - 1) * gap_x;
    const double start_x = (width() - grid_w) * 0.5;
    const double start_y = 84.0 - scroll_pos * (card_h + gap_y);
    const QRectF viewport(0, 74, width(), height() - 190);

    p.save();
    p.setClipRect(viewport);
    const int count = static_cast<int>(filtered_indices.size());
    for (int i = 0; i < count; ++i) {
        const int r = i / cols;
        const int c = i % cols;
        const QRectF card(start_x + c * (card_w + gap_x), start_y + r * (card_h + gap_y), card_w,
                          card_h);
        if (card.bottom() < viewport.top() || card.top() > viewport.bottom()) {
            continue;
        }

        const bool selected = (i == selected_idx);
        const bool hovered = (i == hovered_tile_idx);
        p.setBrush(selected ? tok.surface_alt : tok.surface);
        p.setPen(QPen(selected ? tok.accent_secondary : (hovered ? tok.accent : tok.border),
                      selected ? 2.4 : 1.0));
        p.drawRoundedRect(card, 14, 14);

        const QPixmap art = GetArtForEntry(all_entries[filtered_indices[i]], card_w - 16, true);
        p.drawPixmap(QRectF(card.left() + 8, card.top() + 8, card_w - 16, (card_w - 16) * 1.25),
                     art, art.rect());

        QFont tf = font();
        tf.setPixelSize(12);
        tf.setWeight(QFont::DemiBold);
        p.setFont(tf);
        p.setPen(tok.text_primary);
        p.drawText(QRectF(card.left() + 8, card.bottom() - 36, card_w - 16, 30),
                   Qt::AlignCenter | Qt::TextWordWrap,
                   p.fontMetrics().elidedText(all_entries[filtered_indices[i]].title,
                                              Qt::ElideRight, (card_w - 20) * 2));

        tile_targets.push_back({card, i, QStringLiteral("tile")});
    }
    p.restore();
}

void QtHomeMenuDialog::PaintCarouselStyle(QPainter& p) {
    const auto tok = TokensForTheme(theme);
    const int cover_w = std::clamp(width() / 6, 150, 210);
    const int cover_h = static_cast<int>(cover_w * 1.35);
    const int gap = 26;
    const double center_x = width() * 0.5;
    const double top_y = height() * 0.44 - cover_h * 0.5;
    const int count = static_cast<int>(filtered_indices.size());

    for (int i = 0; i < count; ++i) {
        const double offset = static_cast<double>(i) - scroll_pos;
        const double x = center_x + offset * (cover_w + gap) - cover_w * 0.5;
        if (x + cover_w < -60 || x > width() + 60) {
            continue;
        }
        const bool selected = (i == selected_idx);
        const double scale = selected ? 1.06 : 0.94;
        const double w = cover_w * scale;
        const double h = cover_h * scale;
        const QRectF rect(x + (cover_w - w) * 0.5, top_y + (cover_h - h) * 0.5, w, h);

        const QPixmap art = GetArtForEntry(all_entries[filtered_indices[i]], cover_w, true);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 95));
        p.drawRoundedRect(rect.translated(0, 8), 14, 14);
        p.drawPixmap(rect, art, art.rect());
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(selected ? tok.accent_secondary : tok.border, selected ? 3.0 : 1.0));
        p.drawRoundedRect(rect, 14, 14);

        tile_targets.push_back({rect, i, QStringLiteral("tile")});
    }

    const auto& active = all_entries[filtered_indices[selected_idx]];
    QFont tf = font();
    tf.setPixelSize(22);
    tf.setWeight(QFont::Bold);
    p.setFont(tf);
    p.setPen(tok.text_primary);
    p.drawText(QRectF(48, top_y + cover_h + 26, width() - 96, 32), Qt::AlignCenter,
               p.fontMetrics().elidedText(active.title, Qt::ElideRight, width() - 120));
}

void QtHomeMenuDialog::PaintBottomDock(QPainter& p) {
    const auto tok = TokensForTheme(theme);

    struct DockBtn {
        QString glyph;
        QString label;
        QString action;
        bool primary = false;
    };
    const std::array<DockBtn, 6> btns{{
        {QStringLiteral("▶"), tr("Start"), QStringLiteral("start"), true},
        {QStringLiteral("≡"), tr("Options"), QStringLiteral("sheet"), false},
        {QStringLiteral("❖"), tr("Style"), QStringLiteral("style"), false},
        {QStringLiteral("◐"), tr("Theme"), QStringLiteral("theme"), false},
        {QStringLiteral("⚙"), tr("Settings"), QStringLiteral("settings"), false},
        {QStringLiteral("✕"), tr("Exit"), QStringLiteral("exit"), false},
    }};

    const double btn_d = 48.0;
    const double spacing = 26.0;
    const double total_w = btns.size() * btn_d + (btns.size() - 1) * spacing;
    double x = (width() - total_w) * 0.5;
    const double y = height() - 108.0;

    for (const auto& b : btns) {
        const QRectF circle(x, y, btn_d, btn_d);
        const bool hovered = hovered_action == b.action;
        p.setPen(QPen(hovered ? tok.accent_secondary : (b.primary ? tok.accent : tok.border),
                      hovered || b.primary ? 2.0 : 1.2));
        p.setBrush(b.primary ? QColor(tok.accent.red(), tok.accent.green(), tok.accent.blue(), 46)
                             : (hovered ? tok.surface_alt : tok.surface));
        p.drawEllipse(circle);

        QFont gf = font();
        gf.setPixelSize(18);
        gf.setWeight(QFont::Bold);
        p.setFont(gf);
        p.setPen(b.primary || hovered ? tok.accent_secondary : tok.text_primary);
        p.drawText(circle, Qt::AlignCenter, b.glyph);

        QFont lf = font();
        lf.setPixelSize(11);
        p.setFont(lf);
        p.setPen(tok.text_secondary);
        p.drawText(QRectF(x - 10, y + btn_d + 4, btn_d + 20, 16), Qt::AlignCenter, b.label);

        ui_targets.push_back({circle.adjusted(-6, -4, 6, 20), -1, b.action});
        x += btn_d + spacing;
    }

    // Bottom separator + Switch controller legend
    p.setPen(QPen(tok.border, 1));
    p.drawLine(36, height() - 34, width() - 36, height() - 34);
    QFont hf = font();
    hf.setPixelSize(12);
    p.setFont(hf);
    p.setPen(tok.text_secondary);
    p.drawText(QRectF(36, height() - 32, width() - 72, 26), Qt::AlignVCenter | Qt::AlignRight,
               tr("A / Enter: Start    B / Esc: Back    X: Options    Y: Style    L / R: Filter    "
                  "+ / T: Theme    − / F: Favorite"));
}

void QtHomeMenuDialog::PaintGameSheet(QPainter& p) {
    const auto tok = TokensForTheme(theme);
    const auto& entry = all_entries[filtered_indices[selected_idx]];

    p.save();
    p.setOpacity(sheet_anim);
    p.fillRect(rect(), QColor(4, 9, 18, 185));

    const double sheet_w = std::min(680.0, width() - 80.0);
    const double sheet_h = 370.0;
    const double slide = (1.0 - sheet_anim) * 28.0;
    const QRectF card((width() - sheet_w) * 0.5, (height() - sheet_h) * 0.5 + slide, sheet_w,
                      sheet_h);

    p.setPen(QPen(tok.accent, 1.8));
    p.setBrush(tok.surface);
    p.drawRoundedRect(card, 18, 18);

    const QPixmap art = GetArtForEntry(entry, 168, style != FlowStyle::Home);
    const double art_w = 154.0;
    const double art_h = style == FlowStyle::Home ? 154.0 : 206.0;
    p.drawPixmap(QRectF(card.left() + 26, card.top() + 26, art_w, art_h), art, art.rect());

    const double info_x = card.left() + 202;
    const double info_w = card.right() - info_x - 26;

    QFont tf = font();
    tf.setPixelSize(21);
    tf.setWeight(QFont::Bold);
    p.setFont(tf);
    p.setPen(tok.text_primary);
    p.drawText(QRectF(info_x, card.top() + 24, info_w, 56),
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

    // Action buttons inside sheet
    struct SheetBtn {
        QString label;
        QString action;
        bool primary = false;
    };
    const std::array<SheetBtn, HomeMenuNavigation::SheetActionCount> actions{{
        {tr("Start Game"), QStringLiteral("sheet_launch"), true},
        {entry.is_favorite ? tr("Unfavorite") : tr("Favorite"), QStringLiteral("sheet_favorite"),
         false},
        {tr("Save Folder"), QStringLiteral("sheet_saves"), false},
        {tr("Mod Folder"), QStringLiteral("sheet_mods"), false},
        {tr("Properties"), QStringLiteral("sheet_props"), false},
    }};
    double bx = card.left() + 26;
    const double by = card.bottom() - 64;
    const double bw = (sheet_w - 52 - 4 * 10) / 5.0;
    int action_index = 0;
    for (const auto& a : actions) {
        const QRectF br(bx, by, bw, 38);
        const bool selected = action_index++ == selected_sheet_action;
        const bool hov = hovered_action == a.action;
        p.setPen(QPen(selected ? tok.accent_secondary : (hov ? tok.accent : tok.border),
                      selected ? 2.4 : (a.primary || hov ? 1.8 : 1.0)));
        p.setBrush(selected ? QColor(tok.accent.red(), tok.accent.green(), tok.accent.blue(), 64)
                            : (hov ? tok.surface_alt : tok.bg_top));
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

void QtHomeMenuDialog::PaintEmptyState(QPainter& p) {
    const auto tok = TokensForTheme(theme);
    QFont tf = font();
    tf.setPixelSize(22);
    tf.setWeight(QFont::DemiBold);
    p.setFont(tf);
    p.setPen(tok.text_primary);
    p.drawText(rect().adjusted(48, -40, -48, -40), Qt::AlignCenter,
               category == FilterCategory::All
                   ? tr("No games found in your library.\nAdd a game directory in Veshiru to see "
                        "titles here.")
                   : tr("No titles match this category filter.\nPress L / R or click a tab above "
                        "to switch filters."));
}

void QtHomeMenuDialog::keyPressEvent(QKeyEvent* event) {
    switch (event->key()) {
    case Qt::Key_Escape:
    case Qt::Key_Backspace:
        if (sheet_open) {
            sheet_open = false;
            update();
        } else if (presentation == Presentation::Switch2 && selected_dock_action >= 0 &&
                   !filtered_indices.empty()) {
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
        if (!filtered_indices.empty() && !sheet_open) {
            selected_idx = 0;
            target_scroll_pos = 0.0;
            update();
        }
        return;
    case Qt::Key_End:
        if (!filtered_indices.empty() && !sheet_open) {
            selected_idx = static_cast<int>(filtered_indices.size()) - 1;
            ClampSelection();
            update();
        }
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (sheet_open) {
            ActivateSheetAction(selected_sheet_action);
        } else if (presentation == Presentation::Switch2 && selected_dock_action >= 0) {
            ActivateSwitch2DockAction();
        } else {
            LaunchSelected();
        }
        return;
    case Qt::Key_X:
    case Qt::Key_I:
    case Qt::Key_Menu:
        if (!filtered_indices.empty()) {
            sheet_open = !sheet_open;
            selected_sheet_action = 0;
            update();
        }
        return;
    case Qt::Key_Y:
    case Qt::Key_Tab:
        if (presentation == Presentation::Nx2Flow) {
            CycleStyle();
        }
        return;
    case Qt::Key_T:
        if (presentation == Presentation::Nx2Flow) {
            CycleTheme();
        }
        return;
    case Qt::Key_F:
        ToggleFavoriteSelected();
        return;
    case Qt::Key_BracketLeft:
    case Qt::Key_PageUp:
        CycleCategory(-1);
        return;
    case Qt::Key_BracketRight:
    case Qt::Key_PageDown:
        CycleCategory(1);
        return;
    default:
        QDialog::keyPressEvent(event);
    }
}

void QtHomeMenuDialog::mousePressEvent(QMouseEvent* event) {
    const QPointF pos = event->position();

    // Check UI targets in reverse paint order (sheet buttons first when open)
    for (auto it = ui_targets.rbegin(); it != ui_targets.rend(); ++it) {
        if (!it->rect.contains(pos)) {
            continue;
        }
        const QString& act = it->action;
        if (sheet_open && !act.startsWith(QStringLiteral("sheet_"))) {
            continue;
        }
        if (act == QStringLiteral("switch2_dock") && it->index >= 0 &&
            it->index < HomeMenuNavigation::Switch2DockActionCount) {
            selected_dock_action = it->index;
            ActivateSwitch2DockAction();
            update();
            return;
        }
        if (act == QStringLiteral("profile")) {
            CycleUserProfile();
            return;
        }
        if (act == QStringLiteral("style")) {
            CycleStyle();
            return;
        }
        if (act == QStringLiteral("theme")) {
            CycleTheme();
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
        if (act == QStringLiteral("settings")) {
            emit ConfigureEmulatorRequested();
            return;
        }
        if (act == QStringLiteral("exit")) {
            reject();
            return;
        }
        if (act.startsWith(QStringLiteral("cat_")) && it->index >= 0 && it->index < 4) {
            category = static_cast<FilterCategory>(it->index);
            sheet_open = false;
            RebuildFilteredEntries(SelectedPath());
            return;
        }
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

    for (auto it = ui_targets.rbegin(); it != ui_targets.rend(); ++it) {
        if (it->rect.contains(pos)) {
            next_action = it->action;
            break;
        }
    }
    if (next_action.isEmpty() && !sheet_open) {
        for (auto it = tile_targets.rbegin(); it != tile_targets.rend(); ++it) {
            if (it->rect.contains(pos)) {
                next_tile = it->index;
                break;
            }
        }
    }
    if (next_action != hovered_action || next_tile != hovered_tile_idx) {
        hovered_action = next_action;
        hovered_tile_idx = next_tile;
        setCursor((!hovered_action.isEmpty() || hovered_tile_idx >= 0) ? Qt::PointingHandCursor
                                                                       : Qt::ArrowCursor);
        update();
    }
}

void QtHomeMenuDialog::mouseDoubleClickEvent(QMouseEvent* event) {
    if (sheet_open) {
        return;
    }
    const QPointF pos = event->position();
    for (auto it = tile_targets.rbegin(); it != tile_targets.rend(); ++it) {
        if (it->rect.contains(pos)) {
            selected_idx = it->index;
            ClampSelection();
            LaunchSelected();
            return;
        }
    }
}

void QtHomeMenuDialog::wheelEvent(QWheelEvent* event) {
    if (sheet_open || filtered_indices.empty()) {
        return;
    }
    const int delta = event->angleDelta().y() != 0 ? event->angleDelta().y() : event->angleDelta().x();
    if (delta > 0) {
        MoveSelection(style == FlowStyle::Grid ? 0 : -1, style == FlowStyle::Grid ? -1 : 0);
    } else if (delta < 0) {
        MoveSelection(style == FlowStyle::Grid ? 0 : 1, style == FlowStyle::Grid ? 1 : 0);
    }
}

void QtHomeMenuDialog::resizeEvent(QResizeEvent* event) {
    QDialog::resizeEvent(event);
    art_cache.clear();
    update();
}
