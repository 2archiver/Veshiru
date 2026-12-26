// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include <QWidget>

class QAbstractButton;
class QButtonGroup;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QToolButton;

/// The header over the library and the game: the app's mark, the three library views, one search
/// box and a few large buttons. Every other command stays reachable from the menu behind the More
/// button, which holds the same menus as the classic menu bar.
///
/// The arrow keys and a controller move between its buttons once FocusButtons gave it the focus.
class SimpleHeader : public QWidget {
    Q_OBJECT

public:
    /// The library's views, in the order the header shows them.
    enum class View { Home, Grid, List };

    explicit SimpleHeader(QWidget* parent = nullptr);

    /// The menu the More button opens.
    void SetMoreMenu(QMenu* menu);

    /// Library buttons while no game runs; Pause/Resume and Stop while one does.
    void SetEmulationRunning(bool running, bool paused);

    void SetView(View view);

    void FocusSearch();
    void ClearSearch();

    void FocusButtons();
    /// Moves between the buttons, presses one, or leaves; false while none has the focus.
    bool HandleKey(int key);

signals:
    void SearchChanged(const QString& text);
    void ViewRequested(SimpleHeader::View view);
    void OpenGameRequested();
    void AddFolderRequested();
    void SettingsRequested();
    void PauseRequested();
    void StopRequested();
    /// Down, Escape or Enter in the search box: the library takes the focus back.
    void LeaveRequested();

protected:
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void RetranslateUI();
    /// The buttons on screen, left to right.
    std::vector<QAbstractButton*> VisibleButtons() const;

    QLabel* mark = nullptr;
    QLabel* title = nullptr;
    QWidget* views = nullptr;
    QButtonGroup* view_group = nullptr;
    QPushButton* view_home = nullptr;
    QPushButton* view_grid = nullptr;
    QPushButton* view_list = nullptr;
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
