// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <vector>
#include <QWidget>
#include "veshiru/configuration/configuration_shared.h"

namespace Core {
class System;
}

namespace ConfigurationShared {
class Builder;
}

/// The Shaders tab: shader compilation and caches.
class ConfigureShaders : public ConfigurationShared::Tab {
    Q_OBJECT

public:
    explicit ConfigureShaders(const Core::System& system_,
                              const ConfigurationShared::Builder& builder,
                              QWidget* parent = nullptr);
    ~ConfigureShaders() override;

    void ApplyConfiguration() override;
    void SetConfiguration() override;

    /// Settings the global configuration shows here rather than on the graphics tabs.
    static bool IsShaderSetting(u32 id);

private:
    const Core::System& system;
    std::vector<std::function<void(bool)>> apply_funcs;
};

/// The RAM tab: settings that trade memory use for smoothness (Category::RendererMemory).
class ConfigureRam : public ConfigurationShared::Tab {
    Q_OBJECT

public:
    explicit ConfigureRam(const Core::System& system_, const ConfigurationShared::Builder& builder,
                          QWidget* parent = nullptr);
    ~ConfigureRam() override;

    void ApplyConfiguration() override;
    void SetConfiguration() override;

private:
    const Core::System& system;
    std::vector<std::function<void(bool)>> apply_funcs;
};
