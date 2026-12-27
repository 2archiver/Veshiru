// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: 2016 Citra Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <array>
#include <memory>
#include <QScrollArea>
#include "common/logging.h"
#include "common/settings.h"
#include "common/settings_enums.h"
#include "core/core.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/util/vk.h"
#include "ui_configure.h"
#include "veshiru/configuration/configuration_shared.h"
#include "veshiru/configuration/configure_applets.h"
#include "veshiru/configuration/configure_audio.h"
#include "veshiru/configuration/configure_cpu.h"
#include "veshiru/configuration/configure_debug_tab.h"
#include "veshiru/configuration/configure_dialog.h"
#include "veshiru/configuration/configure_filesystem.h"
#include "veshiru/configuration/configure_frame_generation.h"
#include "veshiru/configuration/configure_general.h"
#include "veshiru/configuration/configure_graphics.h"
#include "veshiru/configuration/configure_graphics_advanced.h"
#include "veshiru/configuration/configure_graphics_extensions.h"
#include "veshiru/configuration/configure_hotkeys.h"
#include "veshiru/configuration/configure_input.h"
#include "veshiru/configuration/configure_input_player.h"
#include "veshiru/configuration/configure_network.h"
#include "veshiru/configuration/configure_performance.h"
#include "veshiru/configuration/configure_profile_manager.h"
#include "veshiru/configuration/configure_system.h"
#include "veshiru/configuration/configure_ui.h"
#include "veshiru/configuration/configure_web.h"
#include "veshiru/hotkeys.h"
#include "veshiru/testing/configure_performance_recording.h"

ConfigureDialog::ConfigureDialog(QWidget* parent, HotkeyRegistry& registry_,
                                 InputCommon::InputSubsystem* input_subsystem,
                                 std::vector<VkDeviceInfo::Record>& vk_device_records,
                                 Core::System& system_, bool enable_web_config)
    : QDialog(parent), ui{std::make_unique<Ui::ConfigureDialog>()}, registry(registry_),
      system{system_},
      builder{std::make_unique<ConfigurationShared::Builder>(this, !system_.IsPoweredOn())},
      applets_tab{std::make_unique<ConfigureApplets>(system_, nullptr, *builder, this)},
      audio_tab{std::make_unique<ConfigureAudio>(system_, nullptr, *builder, this)},
      cpu_tab{std::make_unique<ConfigureCpu>(system_, nullptr, *builder, this)},
      debug_tab_tab{std::make_unique<ConfigureDebugTab>(system_, this)},
      recording_tab{std::make_unique<ConfigurePerformanceRecording>(system_, this)},
      filesystem_tab{std::make_unique<ConfigureFilesystem>(this)},
      general_tab{std::make_unique<ConfigureGeneral>(system_, nullptr, *builder, this)},
      graphics_advanced_tab{
          std::make_unique<ConfigureGraphicsAdvanced>(system_, nullptr, *builder, this)},
      graphics_extensions_tab{
          std::make_unique<ConfigureGraphicsExtensions>(system_, nullptr, *builder, this)},
      frame_gen_tab{std::make_unique<ConfigureFrameGeneration>(system_, nullptr, *builder, this)},
      ui_tab{std::make_unique<ConfigureUi>(system_, this)},
      graphics_tab{std::make_unique<ConfigureGraphics>(
          system_, vk_device_records, [&]() { graphics_advanced_tab->ExposeComputeOption(); },
          [this](Settings::AspectRatio ratio, Settings::ResolutionSetup setup) {
              ui_tab->UpdateScreenshotInfo(ratio, setup);
          },
          nullptr, *builder, this)},
      hotkeys_tab{std::make_unique<ConfigureHotkeys>(system_.HIDCore(), this)},
      input_tab{std::make_unique<ConfigureInput>(system_, this)},
      network_tab{std::make_unique<ConfigureNetwork>(system_, this)},
      performance_state{std::make_unique<Performance::State>()},
      performance_gpu_tab{
          std::make_unique<ConfigureGpu>(*performance_state, vk_device_records, this)},
      performance_shaders_tab{std::make_unique<ConfigureShaders>(system_, *builder, this)},
      performance_ram_tab{std::make_unique<ConfigureRam>(system_, *builder, this)},
      profile_tab{std::make_unique<ConfigureProfileManager>(system_, this)},
      system_tab{std::make_unique<ConfigureSystem>(system_, nullptr, *builder, this)},
      web_tab{std::make_unique<ConfigureWeb>(this)} {
    Settings::SetConfiguringGlobal(true);

    ui->setupUi(this);

    connect(graphics_tab.get(), &ConfigureGraphics::DeviceMemoryChanged,
            graphics_advanced_tab.get(), &ConfigureGraphicsAdvanced::SetDeviceMemory);
    graphics_advanced_tab->SetDeviceMemory(graphics_tab->SelectedDeviceMemory(),
                                           graphics_tab->SelectedMaxDeviceMemory());

    ui->tabWidget->addTab(applets_tab.get(), tr("Applets"));
    ui->tabWidget->addTab(audio_tab.get(), tr("Audio"));
    ui->tabWidget->addTab(cpu_tab.get(), tr("CPU"));
    ui->tabWidget->addTab(debug_tab_tab.get(), tr("Debug"));
    ui->tabWidget->addTab(recording_tab.get(), tr("Performance Recording"));
    ui->tabWidget->addTab(filesystem_tab.get(), tr("Filesystem"));
    ui->tabWidget->addTab(general_tab.get(), tr("General"));
    ui->tabWidget->addTab(graphics_tab.get(), tr("Graphics"));
    ui->tabWidget->addTab(graphics_advanced_tab.get(), tr("GraphicsAdvanced"));
    ui->tabWidget->addTab(graphics_extensions_tab.get(), tr("GraphicsExtra"));
    ui->tabWidget->addTab(frame_gen_tab.get(), tr("Frame Generation"));
    ui->tabWidget->addTab(performance_gpu_tab.get(), tr("GPU"));
    ui->tabWidget->addTab(performance_shaders_tab.get(), tr("Shaders"));
    ui->tabWidget->addTab(performance_ram_tab.get(), tr("RAM"));
    ui->tabWidget->addTab(hotkeys_tab.get(), tr("Hotkeys"));
    ui->tabWidget->addTab(input_tab.get(), tr("Controls"));
    ui->tabWidget->addTab(profile_tab.get(), tr("Profiles"));
    ui->tabWidget->addTab(network_tab.get(), tr("Network"));
    ui->tabWidget->addTab(system_tab.get(), tr("System"));
    ui->tabWidget->addTab(ui_tab.get(), tr("Game List"));
    ui->tabWidget->addTab(web_tab.get(), tr("Web"));

    web_tab->SetWebServiceConfigEnabled(enable_web_config);
    hotkeys_tab->Populate(registry);

    input_tab->Initialize(input_subsystem);

    general_tab->SetResetCallback([&] { this->close(); });

    SetConfiguration();

    const std::array<std::pair<QWidget*, const char*>, 20> tab_icons{{
        {general_tab.get(), "sliders"},
        {hotkeys_tab.get(), "keyboard"},
        {ui_tab.get(), "list"},
        {web_tab.get(), "cloud"},
        {debug_tab_tab.get(), "bug"},
        {recording_tab.get(), "cpu"},
        {system_tab.get(), "system"},
        {profile_tab.get(), "user"},
        {network_tab.get(), "globe"},
        {filesystem_tab.get(), "drive"},
        {applets_tab.get(), "apps"},
        {cpu_tab.get(), "cpu"},
        {graphics_tab.get(), "monitor"},
        {graphics_advanced_tab.get(), "layers"},
        {graphics_extensions_tab.get(), "wand"},
        {frame_gen_tab.get(), "wand"},
        {performance_gpu_tab.get(), "monitor"},
        {performance_shaders_tab.get(), "layers"},
        {performance_ram_tab.get(), "cpu"},
        {audio_tab.get(), "audio"},
    }};
    for (const auto& [tab, icon] : tab_icons) {
        tab->setProperty("tabIcon", QString::fromLatin1(icon));
        ConfigurationShared::UseToggles(tab);
    }
    for (auto* const tab : input_tab->GetSubTabs()) {
        tab->setProperty("tabIcon", QStringLiteral("gamepad"));
    }

    PopulateSelectionList();

    connect(ui->tabWidget, &QTabWidget::currentChanged, this, [this](int index) {
        if (index != -1) {
            debug_tab_tab->SetCurrentIndex(0);
        }
    });
    connect(ui_tab.get(), &ConfigureUi::LanguageChanged, this, &ConfigureDialog::OnLanguageChanged);
    connect(general_tab.get(), &ConfigureGeneral::ExternalContentDirsChanged, this,
            &ConfigureDialog::ExternalContentDirsChanged);
    connect(ui->selectorList, &QListWidget::itemSelectionChanged, this,
            &ConfigureDialog::UpdateVisibleTabs);

    if (system.IsPoweredOn()) {
        QPushButton* apply_button = ui->buttonBox->addButton(QDialogButtonBox::Apply);
        connect(apply_button, &QAbstractButton::clicked, this,
                &ConfigureDialog::HandleApplyButtonClicked);
    }

    ui->selectorList->setFixedWidth(std::max(184, ui->selectorList->sizeHintForColumn(0) +
                                                      2 * ui->selectorList->frameWidth() + 32));
    ConfigurationShared::FitToScreen(this, QSize(1360, 840));
    ui->selectorList->setCurrentRow(0);

    // Selects the leftmost button on the bottom bar (Cancel as of writing)
    ui->buttonBox->setFocus();
}

ConfigureDialog::~ConfigureDialog() {
    // Deleting the tab pages makes the tab widget switch tabs; don't run the handler on a
    // half-destroyed dialog.
    ui->tabWidget->blockSignals(true);
}

void ConfigureDialog::SetConfiguration() {}

void ConfigureDialog::ApplyConfiguration() {
    general_tab->ApplyConfiguration();
    ui_tab->ApplyConfiguration();
    system_tab->ApplyConfiguration();
    profile_tab->ApplyConfiguration();
    filesystem_tab->ApplyConfiguration();
    input_tab->ApplyConfiguration();
    hotkeys_tab->ApplyConfiguration(registry);
    cpu_tab->ApplyConfiguration();
    graphics_tab->ApplyConfiguration();
    graphics_advanced_tab->ApplyConfiguration();
    graphics_extensions_tab->ApplyConfiguration();
    frame_gen_tab->ApplyConfiguration();
    performance_state->Apply();
    performance_shaders_tab->ApplyConfiguration();
    performance_ram_tab->ApplyConfiguration();
    audio_tab->ApplyConfiguration();
    debug_tab_tab->ApplyConfiguration();
    web_tab->ApplyConfiguration();
    network_tab->ApplyConfiguration();
    applets_tab->ApplyConfiguration();
    system.ApplySettings();
    Settings::LogSettings();
}

void ConfigureDialog::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        RetranslateUI();
    }

    QDialog::changeEvent(event);
}

void ConfigureDialog::RetranslateUI() {
    const int old_row = ui->selectorList->currentRow();
    const int old_index = ui->tabWidget->currentIndex();

    ui->retranslateUi(this);

    PopulateSelectionList();
    ui->selectorList->setCurrentRow(old_row);

    UpdateVisibleTabs();
    ui->tabWidget->setCurrentIndex(old_index);
}

void ConfigureDialog::HandleApplyButtonClicked() {
    UISettings::values.configuration_applied = true;
    ApplyConfiguration();
}

Q_DECLARE_METATYPE(QList<QWidget*>);

/// Where a sidebar entry keeps the line shown under the open page's name.
static constexpr int PageTextRole = Qt::UserRole + 1;

void ConfigureDialog::PopulateSelectionList() {
    struct Page {
        QString name;
        const char* icon;
        QString text;
        QList<QWidget*> tabs;
    };
    const std::array<Page, 8> items{{
        {tr("General"),
         "sliders",
         tr("Everyday options, shortcuts, the game list and updates."),
         {general_tab.get(), hotkeys_tab.get(), ui_tab.get(), web_tab.get()}},
        {tr("System"),
         "system",
         tr("The console itself: language, region, profiles, network and storage."),
         {system_tab.get(), profile_tab.get(), network_tab.get(), filesystem_tab.get(),
          applets_tab.get()}},
        {tr("CPU"), "cpu", tr("How the console's processor is emulated."), {cpu_tab.get()}},
        {tr("Graphics"),
         "monitor",
         tr("Resolution, scaling, frame pacing and generated frames."),
         {graphics_tab.get(), graphics_advanced_tab.get(), graphics_extensions_tab.get(),
          frame_gen_tab.get()}},
        {tr("Performance"),
         "layers",
         tr("Your graphics card, shader building and memory."),
         {performance_gpu_tab.get(), performance_shaders_tab.get(), performance_ram_tab.get()}},
        {tr("Audio"), "audio", tr("Output device and volume."), {audio_tab.get()}},
        {tr("Controls"), "gamepad", tr("Controllers, buttons, motion and vibration."),
         input_tab->GetSubTabs()},
        // Last on purpose: tools for testing Veshiru live here, away from the everyday pages.
        // A new one is a tab in this list.
        {tr("Testing"),
         "bug",
         tr("Tools for testing Veshiru and gathering logs. Playing games needs nothing here."),
         {recording_tab.get(), debug_tab_tab.get()}},
    }};

    [[maybe_unused]] const QSignalBlocker blocker(ui->selectorList);

    ui->selectorList->clear();
    for (const auto& [name, icon, text, tabs] : items) {
        auto* const item =
            new QListWidgetItem(ConfigurationShared::PageIcon(QString::fromLatin1(icon)), name);
        item->setData(Qt::UserRole, QVariant::fromValue(tabs));
        item->setData(PageTextRole, text);

        ui->selectorList->addItem(item);
    }
}

void ConfigureDialog::SelectProfilesTab() {
    for (int row = 0; row < ui->selectorList->count(); ++row) {
        const auto tabs =
            qvariant_cast<QList<QWidget*>>(ui->selectorList->item(row)->data(Qt::UserRole));
        if (tabs.contains(profile_tab.get())) {
            ui->selectorList->setCurrentRow(row);
            break;
        }
    }

    ui->tabWidget->setCurrentWidget(profile_tab.get());
}

void ConfigureDialog::OnLanguageChanged(const QString& locale) {
    emit LanguageChanged(locale);
    //  Reloading the game list is needed to force retranslation.
    UISettings::values.is_game_list_reload_pending = true;
    // first apply the configuration, and then restore the display
    ApplyConfiguration();
    RetranslateUI();
    SetConfiguration();
}

void ConfigureDialog::UpdateVisibleTabs() {
    const auto items = ui->selectorList->selectedItems();
    if (items.isEmpty()) {
        return;
    }

    [[maybe_unused]] const QSignalBlocker blocker(ui->tabWidget);

    ui->configurePageTitle->setText(items[0]->text());
    ui->configurePageText->setText(items[0]->data(PageTextRole).toString());

    ui->tabWidget->clear();

    const auto tabs = qvariant_cast<QList<QWidget*>>(items[0]->data(Qt::UserRole));

    for (auto* const tab : tabs) {
        LOG_DEBUG(Frontend, "{}", tab->accessibleName().toStdString());
        auto& area = scroll_areas[tab];
        if (area == nullptr) {
            area = ConfigurationShared::ScrollTab(tab);
        }
        ui->tabWidget->addTab(area,
                              ConfigurationShared::PageIcon(tab->property("tabIcon").toString()),
                              tab->accessibleName());
    }
}
