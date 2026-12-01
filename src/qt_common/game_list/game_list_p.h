// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: 2015 Citra Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <map>
#include <string>
#include <string_view>
#include <utility>

#include <QColor>
#include <QCoreApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QLinearGradient>
#include <QObject>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QStandardItem>
#include <QString>

#include "common/common_types.h"
#include "common/logging.h"
#include "common/string_util.h"
#include "frontend_common/play_time_manager.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/game_list/satsuma_compat.h"
#include "qt_common/qt_common.h"

enum class GameListItemType {
    Game = QStandardItem::UserType + 1,
    CustomDir = QStandardItem::UserType + 2,
    SdmcDir = QStandardItem::UserType + 3,
    UserNandDir = QStandardItem::UserType + 4,
    SysNandDir = QStandardItem::UserType + 5,
    AddDir = QStandardItem::UserType + 6,
    Favorites = QStandardItem::UserType + 7,
};

Q_DECLARE_METATYPE(GameListItemType);

/**
 * Gets the default icon (for games without valid title metadata)
 * @param size The desired width and height of the default icon.
 * @return QPixmap default icon
 */
static bool IsVeshiruTheme() {
    return UISettings::values.theme == "veshiru";
}

static qreal GameListIconDevicePixelRatio() {
    if (const auto* app = qGuiApp) {
        return (std::max)(qreal{1.0}, app->devicePixelRatio());
    }
    return 1.0;
}

static QPixmap GetDefaultIcon(u32 size) {
    const qreal dpr = GameListIconDevicePixelRatio();
    const int side = (std::max)(1, static_cast<int>(size * dpr + 0.5));
    if (size == 0 || !IsVeshiruTheme()) {
        QPixmap icon(side, side);
        icon.setDevicePixelRatio(dpr);
        icon.fill(Qt::transparent);
        return icon;
    }
    // Veshiru Blue draws a game without art as a crisp HiDPI tile with a controller glyph.
    QImage icon(side, side, QImage::Format_ARGB32_Premultiplied);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QLinearGradient bg(0, 0, side, side);
    bg.setColorAt(0.0, QColor(0x0e, 0x21, 0x40));
    bg.setColorAt(1.0, QColor(0x14, 0x30, 0x4f));
    painter.setPen(QPen(QColor(0x27, 0x4c, 0x74), std::max<qreal>(1.0, side * 0.02)));
    painter.setBrush(bg);
    painter.drawRoundedRect(QRectF(0.5, 0.5, side - 1.0, side - 1.0), side * 0.18, side * 0.18);
    const int glyph = side * 3 / 8;
    painter.drawImage(QRect((side - glyph) / 2, (side - glyph) / 2, glyph, glyph),
                      QImage(QStringLiteral(":/veshiru/icons/menu_gamepad@2x.png")));
    painter.end();
    QPixmap out = QPixmap::fromImage(icon);
    out.setDevicePixelRatio(dpr);
    return out;
}

static QPixmap RoundedIcon(const QPixmap& picture, qreal dpr = 1.0) {
    if (!IsVeshiruTheme() || picture.isNull()) {
        return picture;
    }
    QImage icon(picture.size(), QImage::Format_ARGB32_Premultiplied);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath path;
    const qreal radius = picture.width() * 0.18;
    path.addRoundedRect(QRectF(icon.rect()), radius, radius);
    painter.setClipPath(path);
    QPixmap raw = picture;
    raw.setDevicePixelRatio(1.0);
    painter.drawPixmap(0, 0, raw);
    painter.end();
    QPixmap out = QPixmap::fromImage(icon);
    out.setDevicePixelRatio(dpr);
    return out;
}

static QPixmap FormatHiDpiGameIcon(const u8* data, std::size_t byte_len, u32 logical_size,
                                   bool* out_valid = nullptr) {
    const qreal dpr = GameListIconDevicePixelRatio();
    const int phys = (std::max)(1, static_cast<int>(logical_size * dpr + 0.5));
    QImage source;
    const bool loaded =
        data != nullptr && byte_len > 0 &&
        source.loadFromData(data, static_cast<int>(byte_len)) && !source.isNull();
    if (out_valid != nullptr) {
        *out_valid = loaded;
    }
    if (!loaded) {
        return GetDefaultIcon(logical_size);
    }
    QImage scaled =
        source.scaled(phys, phys, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    if (scaled.width() > phys || scaled.height() > phys) {
        scaled = scaled.copy((scaled.width() - phys) / 2, (scaled.height() - phys) / 2, phys, phys);
    }
    return RoundedIcon(QPixmap::fromImage(scaled), dpr);
}

static QPixmap ThemeIcon(const char* name) {
    if (IsVeshiruTheme()) {
        // Veshiru Blue keeps folder rows compact with the 16 px line icons from its set.
        const std::string_view icon{name};
        const char* veshiru_name = icon == "sd_card"    ? "sd"
                                  : icon == "chip"     ? "cpu"
                                  : icon == "list-add" ? "plus"
                                  : icon == "star"     ? "star"
                                                       : "folder";
        QPixmap pixmap(
            QStringLiteral(":/veshiru/icons/menu_%1@2x.png").arg(QLatin1String(veshiru_name)));
        pixmap.setDevicePixelRatio(2.0);
        return pixmap;
    }

    const int size = UISettings::values.folder_icon_size.GetValue();

    return QIcon::fromTheme(QLatin1String(name))
        .pixmap(size, size)
        .scaled(size, size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

class GameListItem : public QStandardItem {

public:
    // used to access type from item index
    static constexpr int TypeRole = Qt::UserRole + 1;
    static constexpr int SortRole = Qt::UserRole + 2;
    GameListItem() = default;
    explicit GameListItem(const QString& string) : QStandardItem(string) {
        setData(string, SortRole);
    }
    /// Shows a cover a row was waiting for; only GameListItemPath has one to show. Exists so the
    /// model can call it without a dynamic_cast (the build has RTTI off).
    virtual void ApplyCover(const QByteArray&) {}
};

/**
 * A specialization of GameListItem for path values.
 * This class ensures that for every full path value it holds, a correct string representation
 * of just the filename (with no extension) will be displayed to the user.
 * If this class receives valid title metadata, it will also display game icons and titles.
 */
class GameListItemPath : public GameListItem {
public:
    static constexpr int TitleRole = SortRole + 1;
    static constexpr int FullPathRole = SortRole + 2;
    static constexpr int ProgramIdRole = SortRole + 3;
    static constexpr int FileTypeRole = SortRole + 4;
    static constexpr int HasIconRole = SortRole + 5;
    static constexpr int VersionRole = SortRole + 6;
    /// True on the row the worker keeps for a game whose file moved or was deleted, so a view
    /// can mark it without comparing a translated string.
    static constexpr int MissingRole = SortRole + 7;
    /// The game's icon file as read, before scaling.
    static constexpr int IconDataRole = SortRole + 8;
    /// The box-art name a game without an icon waits for (qt_common/util/boxart), else empty.
    static constexpr int CoverSlugRole = SortRole + 9;

    GameListItemPath() = default;
    GameListItemPath(const QString& game_path, const std::vector<u8>& picture_data,
                     const QString& game_name, const QString& game_type, u64 program_id,
                     u64 play_time, const QString& patch_versions,
                     const QString& game_version = {}) {
        setData(type(), TypeRole);
        setData(game_path, FullPathRole);
        setData(game_name, TitleRole);
        setData(qulonglong(program_id), ProgramIdRole);
        setData(game_type, FileTypeRole);
        setData(QByteArray(reinterpret_cast<const char*>(picture_data.data()),
                           static_cast<qsizetype>(picture_data.size())),
                IconDataRole);

        const auto readable_play_time =
            play_time > 0 ? QObject::tr("Play Time: %1")
                                .arg(QString::fromStdString(
                                    PlayTime::PlayTimeManager::GetReadablePlayTime(play_time)))
                          : QObject::tr("Never Played");

        // The version is resolved by the game-list worker (GameListVersion::Resolve), not
        // parsed back out of this tooltip; empty means unknown and renders no badge.
        const auto version_line =
            game_version.isEmpty() ? QString{} : QObject::tr("Version: %1").arg(game_version);
        const auto tooltip = version_line.isEmpty()
                                 ? readable_play_time
                                 : QStringLiteral("%1\n%2").arg(readable_play_time, version_line);

        setData(game_version, VersionRole);
        setData(tooltip, Qt::ToolTipRole);

        const u32 size = UISettings::CurrentGameIconSize().GetValue();
        bool valid_icon = false;
        setData(FormatHiDpiGameIcon(picture_data.data(), picture_data.size(), size, &valid_icon),
                Qt::DecorationRole);
        setData(valid_icon, HasIconRole);
    }

    void ApplyArtwork(const QByteArray& png, const QString& resolved_title = {},
                      bool force_title = false) {
        const u32 size = UISettings::CurrentGameIconSize().GetValue();
        bool valid_icon = false;
        const QPixmap pixmap = FormatHiDpiGameIcon(reinterpret_cast<const u8*>(png.constData()),
                                                   static_cast<std::size_t>(png.size()), size,
                                                   &valid_icon);
        if (valid_icon) {
            setData(pixmap, Qt::DecorationRole);
            setData(true, HasIconRole);
            setData(png, IconDataRole);
            setData(QVariant{}, CoverSlugRole);
        }
        if (!resolved_title.isEmpty()) {
            const QString current_title = data(TitleRole).toString();
            const QString base_filename = QFileInfo(data(FullPathRole).toString()).completeBaseName();
            if (force_title || current_title.isEmpty() || current_title == QStringLiteral(" ") ||
                current_title == base_filename) {
                setData(resolved_title, TitleRole);
            }
        }
    }

    /// Shows a box-art image the worker waited for (qt_common/util/boxart) without touching the
    /// title.
    void ApplyCover(const QByteArray& bytes) override {
        if (bytes.isEmpty()) {
            return;
        }
        const u32 size = UISettings::CurrentGameIconSize().GetValue();
        bool valid_icon = false;
        const QPixmap pixmap = FormatHiDpiGameIcon(
            reinterpret_cast<const u8*>(bytes.constData()),
            static_cast<std::size_t>(bytes.size()), size, &valid_icon);
        if (!valid_icon) {
            return;
        }
        setData(pixmap, Qt::DecorationRole);
        setData(true, HasIconRole);
        setData(bytes, IconDataRole);
        setData(QVariant{}, CoverSlugRole);
    }

    int type() const override {
        return static_cast<int>(GameListItemType::Game);
    }

    QVariant data(int role) const override {
        if (role == Qt::DisplayRole || role == SortRole) {
            std::string filename;
            Common::SplitPath(data(FullPathRole).toString().toStdString(), nullptr, &filename,
                              nullptr);

            const std::array<QString, 4> row_data{{
                QString::fromStdString(filename),
                data(FileTypeRole).toString(),
                QString::fromStdString(fmt::format("{:016X}", data(ProgramIdRole).toULongLong())),
                data(TitleRole).toString(),
            }};

            const auto& row1 = row_data.at(UISettings::values.row_1_text_id.GetValue());
            // don't show row 2 on grid view
            switch (UISettings::values.game_list_mode.GetValue()) {

            case Settings::GameListMode::TreeView: {
                const int row2_id = UISettings::values.row_2_text_id.GetValue();

                if (role == SortRole) {
                    return row1.toLower();
                }

                // None
                if (row2_id == 4) {
                    return row1;
                }

                const auto& row2 = row_data.at(row2_id);

                if (row1 == row2) {
                    return row1;
                }

                return QStringLiteral("%1\n    %2").arg(row1, row2);
            }
            case Settings::GameListMode::GridView:
            case Settings::GameListMode::CarouselView:
                return role == SortRole ? row1.toLower() : QVariant{row1};
            default:
                break;
            }
        }

        return GameListItem::data(role);
    }
};

class GameListItemCompat : public GameListItem {
    Q_DECLARE_TR_FUNCTIONS(GameListItemCompat)
public:
    static constexpr int CompatNumberRole = SortRole;
    GameListItemCompat() = default;
    /// The status Satsuma's compatibility list (satsuma_compat.h) records for the game: a coloured
    /// circle and the status text. Empty for a game that is not on the list.
    explicit GameListItemCompat(u64 program_id) {
        setData(type(), TypeRole);
        const auto status = QtCommon::Game::FindSatsumaCompat(program_id);
        if (!status) {
            setData(99, CompatNumberRole);
            return;
        }
        setData(status->rank, CompatNumberRole);
        setText(tr(status->text));
        setToolTip(tr(status->tooltip));
        setData(QtCommon::CreateCirclePixmapFromColor(
                    QColor(QString::fromLatin1(status->color.data(),
                                               static_cast<int>(status->color.size())))),
                Qt::DecorationRole);
    }

    int type() const override {
        return static_cast<int>(GameListItemType::Game);
    }

    bool operator<(const QStandardItem& other) const override {
        return data(CompatNumberRole).toInt() < other.data(CompatNumberRole).toInt();
    }
};

/**
 * A specialization of GameListItem for size values.
 * This class ensures that for every numerical size value it holds (in bytes), a correct
 * human-readable string representation will be displayed to the user.
 */
class GameListItemSize : public GameListItem {
public:
    static constexpr int SizeRole = SortRole;

    GameListItemSize() = default;
    explicit GameListItemSize(const qulonglong size_bytes) {
        setData(type(), TypeRole);
        setData(size_bytes, SizeRole);
    }

    void setData(const QVariant& value, int role) override {
        // By specializing setData for SizeRole, we can ensure that the numerical and string
        // representations of the data are always accurate and in the correct format.
        if (role == SizeRole) {
            qulonglong size_bytes = value.toULongLong();
            GameListItem::setData(QtCommon::ReadableByteSize(size_bytes), Qt::DisplayRole);
            GameListItem::setData(value, SizeRole);
        } else {
            GameListItem::setData(value, role);
        }
    }

    int type() const override {
        return static_cast<int>(GameListItemType::Game);
    }

    /**
     * This operator is, in practice, only used by the TreeView sorting systems.
     * Override it so that it will correctly sort by numerical value instead of by string
     * representation.
     */
    bool operator<(const QStandardItem& other) const override {
        return data(SizeRole).toULongLong() < other.data(SizeRole).toULongLong();
    }
};

/**
 * GameListItem for Play Time values.
 * This object stores the play time of a game in seconds, and its readable
 * representation in minutes/hours
 */
class GameListItemPlayTime : public GameListItem {
public:
    static constexpr int PlayTimeRole = SortRole;

    GameListItemPlayTime() = default;
    explicit GameListItemPlayTime(const qulonglong time_seconds) {
        setData(time_seconds, PlayTimeRole);
    }

    void setData(const QVariant& value, int role) override {
        qulonglong time_seconds = value.toULongLong();
        GameListItem::setData(
            QString::fromStdString(PlayTime::PlayTimeManager::GetReadablePlayTime(time_seconds)),
            Qt::DisplayRole);
        GameListItem::setData(value, PlayTimeRole);
    }

    bool operator<(const QStandardItem& other) const override {
        return data(PlayTimeRole).toULongLong() < other.data(PlayTimeRole).toULongLong();
    }
};

class GameListDir : public GameListItem {
public:
    static constexpr int GameDirRole = Qt::UserRole + 2;

    explicit GameListDir(UISettings::GameDir& directory,
                         GameListItemType dir_type_ = GameListItemType::CustomDir)
        : dir_type{dir_type_} {
        setData(type(), TypeRole);

        UISettings::GameDir* game_dir = &directory;
        setData(QVariant(UISettings::values.game_dirs.indexOf(directory)), GameDirRole);

        const char* icon_name = nullptr;

        switch (dir_type) {
        case GameListItemType::SdmcDir:
            icon_name = "sd_card";
            setData(QObject::tr("Installed SD Titles"), Qt::DisplayRole);
            break;
        case GameListItemType::UserNandDir:
            icon_name = "chip";
            setData(QObject::tr("Installed NAND Titles"), Qt::DisplayRole);
            break;
        case GameListItemType::SysNandDir:
            icon_name = "chip";
            setData(QObject::tr("System Titles"), Qt::DisplayRole);
            break;
        case GameListItemType::CustomDir: {
            const QString path = QString::fromStdString(game_dir->path);
            icon_name = QFileInfo::exists(path) ? "folder" : "bad_folder";
            setData(path, Qt::DisplayRole);
            break;
        }
        default:
            break;
        }

        if (icon_name != nullptr)
            setData(ThemeIcon(icon_name), Qt::DecorationRole);
    }

    int type() const override {
        return static_cast<int>(dir_type);
    }

    /**
     * Override to prevent automatic sorting between folders and the addDir button.
     */
    bool operator<(const QStandardItem& other) const override {
        return false;
    }

private:
    GameListItemType dir_type;
};

class GameListAddDir : public GameListItem {
public:
    explicit GameListAddDir() {
        setData(type(), TypeRole);

        setData(ThemeIcon("list-add"), Qt::DecorationRole);
        setData(QObject::tr("Add New Game Directory"), Qt::DisplayRole);
    }

    int type() const override {
        return static_cast<int>(GameListItemType::AddDir);
    }

    bool operator<(const QStandardItem& other) const override {
        return false;
    }
};

class GameListFavorites : public GameListItem {
public:
    explicit GameListFavorites() {
        setData(type(), TypeRole);

        setData(ThemeIcon("star"), Qt::DecorationRole);
        setData(QObject::tr("Favorites"), Qt::DisplayRole);
    }

    int type() const override {
        return static_cast<int>(GameListItemType::Favorites);
    }

    bool operator<(const QStandardItem& other) const override {
        return false;
    }
};
