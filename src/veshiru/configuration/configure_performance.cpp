// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QGroupBox>
#include <QVBoxLayout>
#include "common/settings.h"
#include "core/core.h"
#include "veshiru/configuration/shared_widget.h"
#include "veshiru/configuration/configure_performance.h"

ConfigureRam::ConfigureRam(const Core::System& system_, const ConfigurationShared::Builder& builder,
                           QWidget* parent)
    : Tab(nullptr, parent), system{system_} {
    setAccessibleName(tr("RAM"));
    auto* const layout = new QVBoxLayout(this);
    auto* const general = new QGroupBox(tr("General"));
    auto* const general_layout = new QVBoxLayout(general);
    for (auto* const setting :
         Settings::values.linkage.by_category[Settings::Category::RendererMemory]) {
        ConfigurationShared::Widget* const widget =
            setting == &Settings::values.nup_cache_mib
                ? builder.BuildWidget(setting, apply_funcs, nullptr,
                                      ConfigurationShared::RequestType::SpinBox, tr(" MiB"))
                : builder.BuildWidget(setting, apply_funcs);
        if (widget == nullptr) {
            continue;
        }
        if (!widget->Valid()) {
            widget->deleteLater();
            continue;
        }
        general_layout->addWidget(widget);
    }
    layout->addWidget(general);
    layout->addStretch(1);
}

ConfigureRam::~ConfigureRam() = default;

void ConfigureRam::ApplyConfiguration() {
    const bool is_powered_on = system.IsPoweredOn();
    for (const auto& func : apply_funcs) {
        func(is_powered_on);
    }
}

void ConfigureRam::SetConfiguration() {}

ConfigureShaders::ConfigureShaders(const Core::System& system_,
                                   const ConfigurationShared::Builder& builder, QWidget* parent)
    : Tab(nullptr, parent), system{system_} {
    setAccessibleName(tr("Shaders"));
    auto* const layout = new QVBoxLayout(this);

    auto& values = Settings::values;
    const auto add_group = [&](const QString& title,
                               std::initializer_list<Settings::BasicSetting*> settings) {
        auto* const group = new QGroupBox(title);
        auto* const group_layout = new QVBoxLayout(group);
        for (Settings::BasicSetting* const setting : settings) {
            ConfigurationShared::Widget* const widget = builder.BuildWidget(setting, apply_funcs);
            if (widget == nullptr) {
                continue;
            }
            if (!widget->Valid()) {
                widget->deleteLater();
                continue;
            }
            group_layout->addWidget(widget);
        }
        if (group_layout->count() == 0) {
            delete group;
            return;
        }
        layout->addWidget(group);
    };

    add_group(tr("Compilation"), {&values.use_asynchronous_shaders});
    add_group(tr("Caches"), {&values.use_disk_shader_cache, &values.use_vulkan_driver_pipeline_cache});
    layout->addStretch(1);
}

ConfigureShaders::~ConfigureShaders() = default;

bool ConfigureShaders::IsShaderSetting(u32 id) {
    const auto& v = Settings::values;
    return id == v.use_asynchronous_shaders.Id() || id == v.use_disk_shader_cache.Id() ||
           id == v.use_vulkan_driver_pipeline_cache.Id();
}

void ConfigureShaders::ApplyConfiguration() {
    const bool is_powered_on = system.IsPoweredOn();
    for (const auto& func : apply_funcs) {
        func(is_powered_on);
    }
}

void ConfigureShaders::SetConfiguration() {}
