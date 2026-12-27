// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// Throwaway branch only: walks the real windows and saves pictures of them.

#include <cstdlib>
#include <functional>
#include <memory>
#include <utility>
#include <vector>
#include <QAbstractItemView>
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QKeyEvent>
#include <QListWidget>
#include <QMenu>
#include <QPixmap>
#include <QScreen>
#include <QTabWidget>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include "common/settings_enums.h"
#include "frontend_common/play_time_manager.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/game_list/game_list_p.h"
#include "qt_common/game_list/model.h"
#include "veshiru/game/game_list.h"
#include "veshiru/game/home_view.h"
#include "veshiru/main_window.h"

namespace {

void PressKey(QWidget* widget, int key) {
    if (widget == nullptr) {
        return;
    }
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QApplication::sendEvent(widget, &press);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
    QApplication::sendEvent(widget, &release);
}

struct Script {
    std::vector<std::pair<int, std::function<void()>>> steps;
    size_t next = 0;
    QString directory;
    QElapsedTimer clock;
    std::vector<std::pair<qint64, QImage>> frames;

    void Add(int delay, std::function<void()> step) {
        steps.emplace_back(delay, std::move(step));
    }

    void Log(const QString& text) const {
        QFile file(directory + QStringLiteral("/log.txt"));
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            QTextStream(&file) << text << "\n";
        }
    }

    void Save(QWidget* widget, const QString& name) const {
        if (widget == nullptr) {
            Log(name + QStringLiteral(": nothing to show"));
            return;
        }
        const QPixmap picture = widget->grab();
        picture.save(directory + QLatin1Char('/') + name + QStringLiteral(".png"));
        Log(QStringLiteral("%1: %2 %3x%4")
                .arg(name, widget->objectName())
                .arg(widget->width())
                .arg(widget->height()));
    }

    void SaveScreen(const QString& name) const {
        QApplication::primaryScreen()->grabWindow(0).save(directory + QLatin1Char('/') + name +
                                                          QStringLiteral(".png"));
    }

    void AddFrames(const QString& name, int count, std::function<QWidget*()> widget,
                   std::vector<std::pair<int, int>> keys = {}) {
        Add(60, [this] {
            frames.clear();
            clock.start();
        });
        for (int i = 0; i < count; ++i) {
            Add(16, [this, widget, keys, i] {
                for (const auto& [frame, key] : keys) {
                    if (frame == i) {
                        PressKey(widget(), key);
                    }
                }
                if (QWidget* const target = widget()) {
                    const qint64 time = clock.elapsed();
                    frames.emplace_back(time, target->grab().toImage());
                }
            });
        }
        Add(10, [this, name] {
            QDir(directory).mkpath(name);
            QFile file(directory + QLatin1Char('/') + name + QStringLiteral("/times.txt"));
            const bool open = file.open(QIODevice::WriteOnly | QIODevice::Text);
            QTextStream times(&file);
            int index = 0;
            for (const auto& [time, image] : frames) {
                const QString path =
                    QStringLiteral("%1/%2.jpg").arg(name).arg(index++, 3, 10, QLatin1Char('0'));
                image.save(directory + QLatin1Char('/') + path, "JPG", 92);
                if (open) {
                    times << time << "\n";
                }
            }
            frames.clear();
        });
    }

    static void Run(const std::shared_ptr<Script>& script) {
        if (script->next >= script->steps.size()) {
            return;
        }
        const auto [delay, step] = script->steps[script->next++];
        QTimer::singleShot(delay, qApp, [script, action = step] {
            // The next step is queued first: this one may open a dialog and only return once it
            // has been closed.
            Run(script);
            action();
        });
    }
};

void Press(QWidget* widget, int key) {
    PressKey(widget, key);
}

void CloseModal() {
    if (auto* const dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
        dialog->reject();
    }
}

} // namespace

void MainWindow::RunUiShots(const QString& directory) {
    QDir().mkpath(directory);
    const auto script = std::make_shared<Script>();
    Script* const s = script.get();
    s->directory = directory;
    const auto modal = [] { return QApplication::activeModalWidget(); };
    const bool empty = qEnvironmentVariableIsSet("VESHIRU_UI_SHOTS_EMPTY");
    const QStringList size = qEnvironmentVariable("VESHIRU_UI_SHOTS_SIZE", QStringLiteral("1600x900"))
                                 .split(QLatin1Char('x'));
    const int shot_width = size[0].toInt();
    const int shot_height = size[1].toInt();
    for (u64 i = 0; i < 12; i += 2) {
        play_time_manager->SetPlayTime(0x0500000000010000ULL + i * 0x10000, 2000 + i * 7000);
    }

    s->Add(500, [this, shot_width, shot_height] {
        showNormal();
        move(0, 0);
        resize(shot_width, shot_height);
    });
    for (int i = 0; i < 8; ++i) {
        s->Add(1500, [s, i, modal] {
            if (QWidget* const dialog = modal()) {
                s->Save(dialog, QStringLiteral("startup_%1").arg(i));
                CloseModal();
            }
        });
    }
    s->Add(500, [this, shot_width, shot_height] {
        move(0, 0);
        resize(shot_width, shot_height);
        activateWindow();
    });
    s->Add(1500, [s, this] {
        s->Save(this, QStringLiteral("home_1"));
        s->SaveScreen(QStringLiteral("screen_home"));
    });
    if (qEnvironmentVariableIsSet("VESHIRU_UI_SHOTS_HOME")) {
        const bool clips = shot_width == 1280;
        s->Add(300, [this] { LaunchSwitch2HomeMenu(); });
        s->Add(900, [modal, shot_width, shot_height] {
            if (auto* const d = modal()) {
                d->move(0, 0);
                d->resize(shot_width, shot_height);
            }
        });
        s->Add(1500, [s, modal] { s->Save(modal(), QStringLiteral("sw_first")); });
        if (clips) {
            s->AddFrames(QStringLiteral("sw_ring"), 145, modal);
            s->AddFrames(QStringLiteral("sw_tour"), 420, modal,
                         {{20, Qt::Key_Left},   {45, Qt::Key_Right},  {75, Qt::Key_Right},
                          {105, Qt::Key_Right}, {135, Qt::Key_Right}, {160, Qt::Key_Right},
                          {200, Qt::Key_Down},  {235, Qt::Key_Right}, {260, Qt::Key_Right},
                          {285, Qt::Key_Left},  {320, Qt::Key_Up},    {350, Qt::Key_Left},
                          {375, Qt::Key_Left}});
        }
        s->Add(200, [modal] { Press(modal(), Qt::Key_Home); });
        s->Add(200, [modal] { Press(modal(), Qt::Key_Right); });
        s->Add(200, [modal] { Press(modal(), Qt::Key_Right); });
        s->Add(1500, [s, modal] { s->Save(modal(), QStringLiteral("sw_third")); });
        s->Add(200, [modal] { Press(modal(), Qt::Key_End); });
        s->Add(1500, [s, modal] { s->Save(modal(), QStringLiteral("sw_end")); });
        s->Add(200, [modal] { Press(modal(), Qt::Key_Left); });
        s->Add(1500, [s, modal] { s->Save(modal(), QStringLiteral("sw_long")); });
        s->Add(200, [modal] { Press(modal(), Qt::Key_X); });
        s->Add(1000, [s, modal] { s->Save(modal(), QStringLiteral("sw_sheet")); });
        s->Add(200, [modal] { Press(modal(), Qt::Key_X); });
        s->Add(200, [modal] { Press(modal(), Qt::Key_Home); });
        s->Add(1500, [modal] { Press(modal(), Qt::Key_Down); });
        s->Add(900, [s, modal] { s->Save(modal(), QStringLiteral("sw_dock")); });
        s->Add(200, [modal] { Press(modal(), Qt::Key_T); });
        s->Add(900, [s, modal] { s->Save(modal(), QStringLiteral("sw_dark_dock")); });
        s->Add(200, [modal] { Press(modal(), Qt::Key_Up); });
        s->Add(900, [s, modal] { s->Save(modal(), QStringLiteral("sw_dark")); });
        s->Add(200, [modal] { Press(modal(), Qt::Key_T); });
        s->Add(500, [] { CloseModal(); });
        s->Add(500, [] { qApp->quit(); });
        s->Add(4000, [] { std::exit(0); });
        Script::Run(script);
        return;
    }
    if (empty) {
        for (int i = 0; i < 2; ++i) {
            s->Add(700, [this] { Press(game_list->GetHomeView(), Qt::Key_Right); });
        }
        s->Add(1200, [s, this] { s->Save(this, QStringLiteral("home_2")); });
        s->Add(100, [this] { Press(game_list->GetHomeView(), Qt::Key_End); });
        s->Add(1200, [s, this] { s->Save(this, QStringLiteral("home_end")); });
        s->Add(500, [] { qApp->quit(); });
        s->Add(4000, [] { std::exit(0); });
        Script::Run(script);
        return;
    }

    const auto home = [this] { return game_list->GetHomeView(); };
    for (int i = 0; i < 2; ++i) {
        s->Add(900, [home] { Press(home(), Qt::Key_Right); });
    }
    s->Add(1200, [s, this] { s->Save(this, QStringLiteral("home_2")); });
    s->AddFrames(QStringLiteral("home_ring"), 110, [this]() -> QWidget* { return this; });
    s->Add(200, [home] { Press(home(), Qt::Key_Right); });
    s->AddFrames(QStringLiteral("home_slide"), 25, [this]() -> QWidget* { return this; });
    s->Add(300, [home] { Press(home(), Qt::Key_Down); });
    s->Add(300, [home] { Press(home(), Qt::Key_Down); });
    s->Add(700, [s, this] { s->Save(this, QStringLiteral("home_tiles")); });
    s->Add(300, [home] { Press(home(), Qt::Key_Right); });
    s->Add(300, [home] { Press(home(), Qt::Key_Return); });
    s->Add(900, [s] {
        s->SaveScreen(QStringLiteral("screen_tile_popup"));
        if (QWidget* const popup = QApplication::activePopupWidget()) {
            popup->close();
        }
    });
    s->Add(300, [home] { Press(home(), Qt::Key_Up); });
    s->Add(400, [home] { Press(home(), Qt::Key_Menu); });
    s->Add(900, [s] {
        s->SaveScreen(QStringLiteral("screen_game_menu"));
        while (QWidget* const popup = QApplication::activePopupWidget()) {
            popup->close();
        }
    });
    s->Add(500, [this] {
        if (auto* const more = findChild<QToolButton*>(QStringLiteral("SimpleHeaderMore"))) {
            more->click();
        }
    });
    s->Add(900, [s] {
        s->SaveScreen(QStringLiteral("screen_more"));
        while (QWidget* const popup = QApplication::activePopupWidget()) {
            popup->close();
        }
    });
    s->Add(500, [this] { resize(1100, 640); });
    s->Add(900, [s, this] { s->Save(this, QStringLiteral("home_small")); });
    s->Add(300, [this] { resize(1600, 900); });

    s->Add(500, [this] { SetGameListMode(Settings::GameListMode::GridView); });
    s->Add(700, [this] {
        for (auto* const view : game_list->findChildren<QAbstractItemView*>()) {
            if (view->isVisible() && view->model() != nullptr && view->model()->rowCount() > 0) {
                view->setFocus();
                view->setCurrentIndex(
                    view->model()->index(2, view->currentIndex().column() < 0
                                                ? 0
                                                : view->currentIndex().column(),
                                         view->rootIndex()));
            }
        }
    });
    s->Add(1200, [s, this] { s->Save(this, QStringLiteral("library")); });
    s->Add(300, [this] { SetGameListMode(Settings::GameListMode::TreeView); });
    s->Add(1200, [s, this] { s->Save(this, QStringLiteral("list")); });
    s->Add(300, [this] { SetGameListMode(Settings::GameListMode::CarouselView); });

    s->Add(500, [this] { OnConfigure(); });
    s->Add(2500, [] {});
    for (int row = 0; row < 8; ++row) {
        s->Add(300, [row, modal] {
            QWidget* const dialog = modal();
            if (auto* const list = dialog != nullptr ? dialog->findChild<QListWidget*>(
                                                           QStringLiteral("selectorList"))
                                                     : nullptr) {
                list->setCurrentRow(row);
            }
        });
        for (int tab = 0; tab < 6; ++tab) {
            s->Add(120, [s, row, tab, modal] {
                QWidget* const dialog = modal();
                auto* const tabs =
                    dialog != nullptr
                        ? dialog->findChild<QTabWidget*>(QStringLiteral("tabWidget"))
                        : nullptr;
                if (tabs == nullptr || tab >= tabs->count() || (row == 6 && tab > 0 && tab < 5)) {
                    return;
                }
                tabs->setCurrentIndex(tab);
                QApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 200);
                s->Save(dialog, QStringLiteral("settings_%1_%2").arg(row).arg(tab));
            });
        }
    }
    s->Add(300, [] { CloseModal(); });
    s->Add(800, [this] {
        const auto* const model = game_list->GetModel();
        for (int row = 0; row < model->rowCount(); ++row) {
            const QString path = model->index(row, GameListModel::COLUMN_NAME)
                                     .data(GameListItemPath::FullPathRole)
                                     .toString();
            if (path.endsWith(QStringLiteral(".nro"))) {
                OnGameListOpenPerGameProperties(path.toStdString());
                break;
            }
        }
    });
    s->Add(2500, [s, modal] {
        s->Save(modal(), QStringLiteral("properties"));
        CloseModal();
    });
    s->Add(800, [this] { OnAbout(); });
    s->Add(1000, [s, modal] {
        s->Save(modal(), QStringLiteral("about"));
        CloseModal();
    });

    s->Add(800, [this] { LaunchSwitch2HomeMenu(); });
    s->Add(2500, [s, modal] {
        s->Save(modal(), QStringLiteral("switch_home"));
        Press(modal(), Qt::Key_Right);
    });
    s->Add(1200, [] {});
    s->AddFrames(QStringLiteral("switch_home_ring"), 145, modal);
    s->Add(400, [modal] { Press(modal(), Qt::Key_Down); });
    s->Add(900, [s, modal] { s->Save(modal(), QStringLiteral("switch_home_dock")); });
    s->Add(300, [] { CloseModal(); });

    s->Add(1000, [this] {
        UISettings::values.simple_ui = false;
        ApplySimpleUi();
    });
    s->Add(1200, [s, this] { s->Save(this, QStringLiteral("classic")); });
    s->Add(300, [this] {
        UISettings::values.simple_ui = true;
        ApplySimpleUi();
    });
    s->Add(800, [s, this] {
        s->Save(this, QStringLiteral("home_last"));
        s->Log(QStringLiteral("done"));
        close();
    });
    s->Add(5000, [] { std::exit(0); });
    Script::Run(script);
}
