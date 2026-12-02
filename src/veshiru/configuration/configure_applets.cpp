// SPDX-License-Identifier: GPL-2.0-or-later

#include <QComboBox>
#include <QLabel>
#include "common/settings.h"
#include "core/core.h"
#include "qt_common/config/uisettings.h"
#include "ui_configure_applets.h"
#include "veshiru/configuration/configuration_shared.h"
#include "veshiru/configuration/configure_applets.h"
#include "veshiru/configuration/shared_widget.h"

ConfigureApplets::ConfigureApplets(Core::System& system_,
                                   std::shared_ptr<std::vector<ConfigurationShared::Tab*>> group_,
                                   const ConfigurationShared::Builder& builder, QWidget* parent)
    : Tab(group_, parent), ui{std::make_unique<Ui::ConfigureApplets>()}, system{system_} {
    ui->setupUi(this);

    Setup(builder);

    SetConfiguration();
}

ConfigureApplets::~ConfigureApplets() = default;

void ConfigureApplets::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        RetranslateUI();
    }

    QWidget::changeEvent(event);
}

void ConfigureApplets::RetranslateUI() {
    ui->retranslateUi(this);
    if (custom_home_style == nullptr) {
        return;
    }
    custom_home_label->setText(tr("Custom HOME Menu style"));
    custom_home_style->setItemText(0, tr("nx2-flow"));
    custom_home_style->setItemText(1, tr("Switch 2-inspired"));
    home_hint->setText(
        tr("Set HOME Menu to Custom frontend and choose a style above, or launch either "
           "directly from Tools > Launch Applet. Custom menus do not need firmware or keys; "
           "games may still require them."));
}

void ConfigureApplets::Setup(const ConfigurationShared::Builder& builder) {
    auto& library_applets_layout = *ui->group_library_applet_modes->layout();
    std::map<u32, QWidget*> applets_hold{};

    std::vector<Settings::BasicSetting*> settings;
    auto push = [&settings](auto& list) {
        for (auto setting : list) {
            settings.push_back(setting);
        }
    };

    push(Settings::values.linkage.by_category[Settings::Category::LibraryApplet]);

    for (auto setting : settings) {
        ConfigurationShared::Widget* widget = builder.BuildWidget(setting, apply_funcs);

        if (widget == nullptr) {
            continue;
        }
        if (!widget->Valid()) {
            widget->deleteLater();
            continue;
        }

        // Untested applets
        if (setting->Id() == Settings::values.data_erase_applet_mode.Id() ||
            setting->Id() == Settings::values.net_connect_applet_mode.Id() ||
            setting->Id() == Settings::values.shop_applet_mode.Id() ||
            setting->Id() == Settings::values.login_share_applet_mode.Id() ||
            setting->Id() == Settings::values.wifi_web_auth_applet_mode.Id() ||
            setting->Id() == Settings::values.my_page_applet_mode.Id()) {
            widget->setHidden(true);
        }

        applets_hold.emplace(setting->Id(), widget);
    }
    for (const auto& [label, widget] : applets_hold) {
        library_applets_layout.addWidget(widget);
    }

    custom_home_label = new QLabel(this);
    custom_home_style = new QComboBox(this);
    custom_home_style->addItem(QString{});
    custom_home_style->addItem(QString{});
    custom_home_label->setBuddy(custom_home_style);
    library_applets_layout.addWidget(custom_home_label);
    library_applets_layout.addWidget(custom_home_style);

    home_hint = new QLabel(this);
    home_hint->setWordWrap(true);
    home_hint->setObjectName(QStringLiteral("AppletsHint"));
    library_applets_layout.addWidget(home_hint);
    RetranslateUI();
}

void ConfigureApplets::SetConfiguration() {
    const u32 style = UISettings::values.custom_home_menu_style.GetValue();
    custom_home_style->setCurrentIndex(style <= 1 ? static_cast<int>(style) : 0);
}

void ConfigureApplets::ApplyConfiguration() {
    const bool powered_on = system.IsPoweredOn();
    for (const auto& func : apply_funcs) {
        func(powered_on);
    }
    UISettings::values.custom_home_menu_style = static_cast<u32>(custom_home_style->currentIndex());
}
