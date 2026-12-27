// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>

#include <QAbstractButton>
#include <QButtonGroup>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>

#include "veshiru/simple_header.h"

namespace {
// One height for the search box and every button, so the bar reads as one row of pills.
constexpr int ControlHeight = 36;
} // Anonymous namespace

SimpleHeader::SimpleHeader(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("SimpleHeader"));
    setAttribute(Qt::WA_StyledBackground, true);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(20, 12, 20, 12);
    layout->setSpacing(8);

    mark = new QLabel;
    mark->setPixmap(QIcon(QStringLiteral(":/icons/default/256x256/veshiru.png")).pixmap(30));
    layout->addWidget(mark);
    title = new QLabel(QStringLiteral("Veshiru"));
    title->setObjectName(QStringLiteral("SimpleHeaderTitle"));
    layout->addWidget(title);
    layout->addSpacing(14);

    const auto prepare = [this](QAbstractButton* button, const char* object_name) {
        button->setObjectName(QString::fromLatin1(object_name));
        button->setFocusPolicy(Qt::NoFocus);
        button->setCursor(Qt::PointingHandCursor);
        button->installEventFilter(this);
    };

    // Home, Library and List as one switch
    views = new QWidget;
    views->setObjectName(QStringLiteral("SimpleHeaderViews"));
    views->setAttribute(Qt::WA_StyledBackground, true);
    views->setFixedHeight(ControlHeight);
    auto* views_layout = new QHBoxLayout(views);
    views_layout->setContentsMargins(3, 3, 3, 3);
    views_layout->setSpacing(2);
    view_group = new QButtonGroup(this);
    const auto make_view = [&](View view) {
        auto* button = new QPushButton;
        prepare(button, "SimpleHeaderView");
        button->setCheckable(true);
        view_group->addButton(button, static_cast<int>(view));
        views_layout->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, view] { emit ViewRequested(view); });
        return button;
    };
    view_home = make_view(View::Home);
    view_grid = make_view(View::Grid);
    view_list = make_view(View::List);
    layout->addWidget(views);
    layout->addSpacing(8);

    search = new QLineEdit;
    search->setObjectName(QStringLiteral("SimpleHeaderSearch"));
    search->setClearButtonEnabled(true);
    search->setMinimumWidth(140);
    search->setMaximumWidth(420);
    search->setFixedHeight(ControlHeight);
    search->setFocusPolicy(Qt::ClickFocus);
    search->installEventFilter(this);
    connect(search, &QLineEdit::textChanged, this, &SimpleHeader::SearchChanged);
    connect(search, &QLineEdit::returnPressed, this, &SimpleHeader::LeaveRequested);
    layout->addWidget(search, 1);
    layout->addStretch(1);

    const auto make_button = [&](const char* object_name) {
        auto* button = new QPushButton;
        prepare(button, object_name);
        button->setFixedHeight(ControlHeight);
        layout->addWidget(button);
        return button;
    };
    pause = make_button("SimpleHeaderPrimary");
    stop = make_button("SimpleHeaderButton");
    open_game = make_button("SimpleHeaderButton");
    add_folder = make_button("SimpleHeaderButton");
    settings = make_button("SimpleHeaderButton");
    connect(open_game, &QPushButton::clicked, this, &SimpleHeader::OpenGameRequested);
    connect(add_folder, &QPushButton::clicked, this, &SimpleHeader::AddFolderRequested);
    connect(pause, &QPushButton::clicked, this, &SimpleHeader::PauseRequested);
    connect(stop, &QPushButton::clicked, this, &SimpleHeader::StopRequested);
    connect(settings, &QPushButton::clicked, this, &SimpleHeader::SettingsRequested);

    more = new QToolButton;
    prepare(more, "SimpleHeaderMore");
    more->setPopupMode(QToolButton::InstantPopup);
    more->setToolButtonStyle(Qt::ToolButtonTextOnly);
    more->setFixedHeight(ControlHeight);
    layout->addWidget(more);

    RetranslateUI();
    SetEmulationRunning(false, false);
}

void SimpleHeader::SetMoreMenu(QMenu* menu) {
    more->setMenu(menu);
}

void SimpleHeader::SetEmulationRunning(bool running_, bool paused_) {
    running = running_;
    paused = paused_;
    views->setVisible(!running);
    search->setVisible(!running);
    open_game->setVisible(!running);
    add_folder->setVisible(!running);
    pause->setVisible(running);
    stop->setVisible(running);
    pause->setText(paused ? tr("Resume") : tr("Pause"));
}

void SimpleHeader::SetView(View view) {
    if (auto* const button = view_group->button(static_cast<int>(view))) {
        button->setChecked(true);
    }
}

void SimpleHeader::FocusSearch() {
    if (search->isVisible()) {
        search->setFocus(Qt::ShortcutFocusReason);
        search->selectAll();
    }
}

void SimpleHeader::ClearSearch() {
    search->clear();
}

std::vector<QAbstractButton*> SimpleHeader::VisibleButtons() const {
    std::vector<QAbstractButton*> buttons;
    for (QAbstractButton* const button : std::initializer_list<QAbstractButton*>{
             view_home, view_grid, view_list, pause, stop, open_game, add_folder, settings, more}) {
        if (button->isVisible() && button->isEnabled()) {
            buttons.push_back(button);
        }
    }
    return buttons;
}

void SimpleHeader::FocusButtons() {
    if (auto* const current = view_group->checkedButton(); current && current->isVisible()) {
        current->setFocus(Qt::OtherFocusReason);
    } else if (const auto buttons = VisibleButtons(); !buttons.empty()) {
        buttons.front()->setFocus(Qt::OtherFocusReason);
    }
}

bool SimpleHeader::HandleKey(int key) {
    const auto buttons = VisibleButtons();
    const auto current = std::ranges::find_if(
        buttons, [](const QAbstractButton* button) { return button->hasFocus(); });
    if (current == buttons.end()) {
        return false;
    }
    switch (key) {
    case Qt::Key_Left:
        if (current != buttons.begin()) {
            (*std::prev(current))->setFocus(Qt::OtherFocusReason);
        }
        return true;
    case Qt::Key_Right:
        if (std::next(current) != buttons.end()) {
            (*std::next(current))->setFocus(Qt::OtherFocusReason);
        }
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (*current == more) {
            more->showMenu();
        } else {
            (*current)->click();
        }
        return true;
    case Qt::Key_Down:
    case Qt::Key_Escape:
        emit LeaveRequested();
        return true;
    default:
        return key != Qt::Key_X && key != Qt::Key_Y && key != Qt::Key_F;
    }
}

bool SimpleHeader::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::KeyPress) {
        const auto* const key_event = static_cast<QKeyEvent*>(event);
        const int key = key_event->key();
        if (watched == search) {
            if (key == Qt::Key_Down) {
                emit LeaveRequested();
                return true;
            }
            if (key == Qt::Key_Escape) {
                search->clear();
                emit LeaveRequested();
                return true;
            }
        } else if (key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_Down ||
                   key == Qt::Key_Escape || key == Qt::Key_Return || key == Qt::Key_Enter ||
                   key == Qt::Key_Space) {
            return HandleKey(key);
        }
    }
    return QWidget::eventFilter(watched, event);
}

void SimpleHeader::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        RetranslateUI();
    }
    QWidget::changeEvent(event);
}

void SimpleHeader::RetranslateUI() {
    view_home->setText(tr("Home"));
    view_home->setToolTip(tr("Your games in one row, last played first"));
    view_grid->setText(tr("Library"));
    view_grid->setToolTip(tr("Every game as a grid of covers"));
    view_list->setText(tr("List"));
    view_list->setToolTip(tr("Every game with its details, by folder"));
    search->setPlaceholderText(tr("Search games"));
    open_game->setText(tr("Open Game"));
    open_game->setToolTip(tr("Start a game file that isn't in your library"));
    add_folder->setText(tr("Add Folder"));
    add_folder->setToolTip(tr("Add a folder of games to your library"));
    pause->setText(paused ? tr("Resume") : tr("Pause"));
    stop->setText(tr("Stop"));
    settings->setText(tr("Settings"));
    more->setText(tr("More"));
    more->setToolTip(tr("Every menu: File, Emulation, View, Tools, Multiplayer and Help"));
}
