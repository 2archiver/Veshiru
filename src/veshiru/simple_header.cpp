// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QEvent>
#include <QHBoxLayout>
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
    layout->setContentsMargins(16, 10, 16, 10);
    layout->setSpacing(8);

    title = new QLabel(QStringLiteral("Veshiru"));
    title->setObjectName(QStringLiteral("SimpleHeaderTitle"));
    layout->addWidget(title);
    layout->addSpacing(12);

    search = new QLineEdit;
    search->setObjectName(QStringLiteral("SimpleHeaderSearch"));
    search->setClearButtonEnabled(true);
    search->setMinimumWidth(220);
    search->setMaximumWidth(480);
    search->setFixedHeight(ControlHeight);
    connect(search, &QLineEdit::textChanged, this, &SimpleHeader::SearchChanged);
    layout->addWidget(search, 1);
    layout->addStretch(1);

    const auto make_button = [this, layout](const char* object_name) {
        auto* button = new QPushButton;
        button->setObjectName(QString::fromLatin1(object_name));
        button->setFocusPolicy(Qt::NoFocus);
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedHeight(ControlHeight);
        layout->addWidget(button);
        return button;
    };
    open_game = make_button("SimpleHeaderPrimary");
    add_folder = make_button("SimpleHeaderButton");
    pause = make_button("SimpleHeaderPrimary");
    stop = make_button("SimpleHeaderButton");
    settings = make_button("SimpleHeaderButton");
    connect(open_game, &QPushButton::clicked, this, &SimpleHeader::OpenGameRequested);
    connect(add_folder, &QPushButton::clicked, this, &SimpleHeader::AddFolderRequested);
    connect(pause, &QPushButton::clicked, this, &SimpleHeader::PauseRequested);
    connect(stop, &QPushButton::clicked, this, &SimpleHeader::StopRequested);
    connect(settings, &QPushButton::clicked, this, &SimpleHeader::SettingsRequested);

    more = new QToolButton;
    more->setObjectName(QStringLiteral("SimpleHeaderMore"));
    more->setFocusPolicy(Qt::NoFocus);
    more->setCursor(Qt::PointingHandCursor);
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
    search->setVisible(!running);
    open_game->setVisible(!running);
    add_folder->setVisible(!running);
    pause->setVisible(running);
    stop->setVisible(running);
    pause->setText(paused ? tr("Resume") : tr("Pause"));
}

void SimpleHeader::FocusSearch() {
    if (search->isVisible()) {
        search->setFocus();
        search->selectAll();
    }
}

void SimpleHeader::ClearSearch() {
    search->clear();
}

void SimpleHeader::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        RetranslateUI();
    }
    QWidget::changeEvent(event);
}

void SimpleHeader::RetranslateUI() {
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
