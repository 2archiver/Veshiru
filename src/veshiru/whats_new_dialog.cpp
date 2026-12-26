// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCheckBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include "qt_common/config/uisettings.h"
#include "veshiru/configuration/configuration_shared.h"
#include "veshiru/whats_new_dialog.h"

namespace {

QWidget* Item(const QString& icon, const QString& title, const QString& text) {
    auto* const item = new QWidget;
    item->setObjectName(QStringLiteral("WhatsNewItem"));
    item->setAttribute(Qt::WA_StyledBackground);
    auto* const layout = new QHBoxLayout(item);
    layout->setContentsMargins(0, 12, 0, 12);
    layout->setSpacing(14);

    auto* const badge = new QLabel;
    badge->setObjectName(QStringLiteral("WhatsNewBadge"));
    badge->setFixedSize(36, 36);
    badge->setAlignment(Qt::AlignCenter);
    badge->setPixmap(QIcon(QStringLiteral(":/veshiru/icons/whatsnew_%1.png").arg(icon)).pixmap(18));
    layout->addWidget(badge, 0, Qt::AlignTop);

    auto* const column = new QVBoxLayout;
    column->setSpacing(4);
    auto* const heading = new QLabel(title);
    heading->setObjectName(QStringLiteral("WhatsNewHeading"));
    QFont bold = heading->font();
    bold.setBold(true);
    heading->setFont(bold);
    auto* const body = new QLabel(text);
    body->setObjectName(QStringLiteral("WhatsNewText"));
    body->setWordWrap(true);
    column->addWidget(heading);
    column->addWidget(body);
    layout->addLayout(column, 1);
    return item;
}

} // namespace

WhatsNewDialog::WhatsNewDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("WhatsNewDialog"));
    setWindowTitle(tr("What's New in Veshiru"));

    auto* const root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* const content = new QWidget;
    auto* const body = new QVBoxLayout(content);
    body->setContentsMargins(24, 20, 24, 8);
    body->setSpacing(0);

    auto* const header = new QHBoxLayout;
    header->setSpacing(14);
    header->setContentsMargins(0, 0, 0, 10);
    auto* const logo = new QLabel;
    logo->setPixmap(QIcon(QStringLiteral(":/icons/default/256x256/veshiru.png")).pixmap(44));
    header->addWidget(logo, 0, Qt::AlignTop);
    auto* const titles = new QVBoxLayout;
    titles->setSpacing(3);
    auto* const title = new QLabel(tr("A new home for your games"));
    title->setObjectName(QStringLiteral("WhatsNewTitle"));
    QFont title_font = title->font();
    title_font.setBold(true);
    title_font.setPointSizeF(title_font.pointSizeF() * 1.35);
    title->setFont(title_font);
    auto* const subtitle = new QLabel(
        tr("Veshiru has been redesigned. Your games, saves and settings are where they were."));
    subtitle->setObjectName(QStringLiteral("WhatsNewText"));
    subtitle->setWordWrap(true);
    titles->addWidget(title);
    titles->addWidget(subtitle);
    header->addLayout(titles, 1);
    body->addLayout(header);

    body->addWidget(Item(QStringLiteral("wand"), tr("The home screen"),
                         tr("Your games sit in one row, last played first. The selected game opens "
                            "into a wide card with Play, Options and Favorite, lit by the colors "
                            "of its own cover. Library and List, at the top, are the grid and the "
                            "table.")));
    body->addWidget(Item(QStringLiteral("gamepad"), tr("Play it from the couch"),
                         tr("Everything on the home screen works with a controller or the arrow "
                            "keys: pick a game, press A to play, or go down to the tiles for "
                            "docked mode, upscaling, frame generation and volume.")));
    body->addWidget(Item(QStringLiteral("sliders"), tr("Settings, laid out again"),
                         tr("The same options on clearer pages. Logs and debugging tools moved "
                            "from General to a page of their own, Testing, at the end of the "
                            "list.")));
    body->addWidget(Item(QStringLiteral("reset"), tr("Prefer the old layout?"),
                         tr("The menus are under More, at the top right. View > Simple Interface "
                            "brings back the menu bar and the full status bar. Help > What's New "
                            "in Veshiru shows this again.")));
    auto* const scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(content);
    root->addWidget(scroll, 1);

    auto* const footer = new QWidget;
    footer->setObjectName(QStringLiteral("WhatsNewFooter"));
    footer->setAttribute(Qt::WA_StyledBackground);
    auto* const buttons = new QHBoxLayout(footer);
    buttons->setContentsMargins(20, 12, 20, 12);
    buttons->setSpacing(8);
    dont_show_again = new QCheckBox(tr("Don't show again"));
    dont_show_again->setChecked(!UISettings::values.show_whats_new.GetValue());
    buttons->addWidget(dont_show_again);
    buttons->addStretch(1);
    auto* const configure = new QPushButton(tr("Open Configure"));
    configure->setAutoDefault(false);
    connect(configure, &QPushButton::clicked, this, [this] {
        open_configure = true;
        accept();
    });
    buttons->addWidget(configure);
    auto* const got_it = new QPushButton(tr("Got it"));
    got_it->setDefault(true);
    connect(got_it, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(got_it);
    root->addWidget(footer);

    ensurePolished();
    ConfigurationShared::FitToScreen(
        this, QSize(600, body->heightForWidth(600) + footer->sizeHint().height()));
}

WhatsNewDialog::~WhatsNewDialog() = default;

void WhatsNewDialog::done(int result) {
    UISettings::values.show_whats_new = !dont_show_again->isChecked();
    QDialog::done(result);
}
