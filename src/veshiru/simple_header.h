// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QWidget>

class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QToolButton;

/// The simple interface's header: the app name, one search box for the library and a few large
/// buttons. Every other command stays reachable from the menu behind the More button, which holds
/// the same menus as the classic menu bar.
class SimpleHeader : public QWidget {
    Q_OBJECT

public:
    explicit SimpleHeader(QWidget* parent = nullptr);

    /// The menu the More button opens.
    void SetMoreMenu(QMenu* menu);

    /// Library buttons while no game runs; Pause/Resume and Stop while one does.
    void SetEmulationRunning(bool running, bool paused);

    void FocusSearch();
    void ClearSearch();

signals:
    void SearchChanged(const QString& text);
    void OpenGameRequested();
    void AddFolderRequested();
    void SettingsRequested();
    void PauseRequested();
    void StopRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    void RetranslateUI();

    QLabel* title = nullptr;
    QLineEdit* search = nullptr;
    QPushButton* open_game = nullptr;
    QPushButton* add_folder = nullptr;
    QPushButton* pause = nullptr;
    QPushButton* stop = nullptr;
    QPushButton* settings = nullptr;
    QToolButton* more = nullptr;
    bool running = false;
    bool paused = false;
};
