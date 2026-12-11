// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: 2016 Citra Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <array>
#include <functional>
#include <map>
#include <vector>
#include <QBoxLayout>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>
#include <QStringList>
#include <QStringLiteral>
#include <QtCore/qobjectdefs.h>
#include <qabstractbutton.h>
#include <qboxlayout.h>
#include <qcombobox.h>
#include <qcoreevent.h>
#include <qglobal.h>
#include <qgridlayout.h>
#include <vulkan/vulkan_core.h>

#include "common/common_types.h"
#include "common/settings.h"
#include "common/settings_enums.h"
#include "core/core.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/util/vk.h"
#include "ui_configure_graphics.h"
#include "veshiru/configuration/configuration_shared.h"
#include "veshiru/configuration/configure_graphics.h"
#include "veshiru/configuration/configure_frame_generation.h"
#include "veshiru/configuration/amd_fsr4_panel.h"
#include "veshiru/configuration/nvidia_dlss_panel.h"
#include "veshiru/configuration/shared_widget.h"
#include "veshiru/configuration/vtx_hle_grey.h"

#ifdef HAS_RESHADE
#include "veshiru/configuration/configure_post_processing.h"
#endif

ConfigureGraphics::ConfigureGraphics(
    const Core::System& system_, std::vector<VkDeviceInfo::Record>& records_,
    const std::function<void()>& expose_compute_option_,
    const std::function<void(Settings::AspectRatio, Settings::ResolutionSetup)>&
        update_aspect_ratio_,
    std::shared_ptr<std::vector<ConfigurationShared::Tab*>> group_,
    const ConfigurationShared::Builder& builder, QWidget* parent)
    : ConfigurationShared::Tab(group_, parent), ui{std::make_unique<Ui::ConfigureGraphics>()},
      records{records_}, expose_compute_option{expose_compute_option_},
      update_aspect_ratio{update_aspect_ratio_}, system{system_},
      combobox_translations{builder.ComboboxTranslations()} {
    vtx_hle = &builder.VtxHle();
    vulkan_device = Settings::values.vulkan_device.GetValue();
    RetrieveVulkanDevices();

    ui->setupUi(this);

    Setup(builder);

    for (const auto& device : vulkan_devices) {
        vulkan_device_combobox->addItem(device);
    }

    UpdateBackgroundColorButton(QColor::fromRgb(Settings::values.bg_red.GetValue(),
                                                Settings::values.bg_green.GetValue(),
                                                Settings::values.bg_blue.GetValue()));
    UpdateAPILayout();
    PopulateVSyncModeSelection(false); //< must happen after UpdateAPILayout

    // VSync setting needs to be determined after populating the VSync combobox
    const auto vsync_mode_setting = Settings::values.vsync_mode.GetValue();
    const auto vsync_mode = VSyncSettingToMode(vsync_mode_setting);
    int index{};
    for (const auto mode : vsync_mode_combobox_enum_map) {
        if (mode == vsync_mode) {
            break;
        }
        index++;
    }
    if (static_cast<unsigned long>(index) < vsync_mode_combobox_enum_map.size()) {
        vsync_mode_combobox->setCurrentIndex(index);
    }

    connect(api_combobox, qOverload<int>(&QComboBox::activated), this, [this] {
        UpdateAPILayout();
        PopulateVSyncModeSelection(false);
        emit DeviceMemoryChanged(SelectedDeviceMemory(), SelectedMaxDeviceMemory());
    });
    connect(vulkan_device_combobox, qOverload<int>(&QComboBox::activated), this,
            [this](int device) {
                UpdateDeviceSelection(device);
                PopulateVSyncModeSelection(false);
                emit DeviceMemoryChanged(SelectedDeviceMemory(), SelectedMaxDeviceMemory());
                UpdatePerformanceProfileSummary();
            });
    UpdatePerformanceProfileSummary();
    connect(ui->bg_button, &QPushButton::clicked, this, [this] {
        const QColor new_bg_color = QColorDialog::getColor(bg_color);
        if (!new_bg_color.isValid()) {
            return;
        }
        UpdateBackgroundColorButton(new_bg_color);
    });

    const auto& update_screenshot_info = [this, &builder]() {
        const auto& combobox_enumerations = builder.ComboboxTranslations().at(
            Settings::EnumMetadata<Settings::AspectRatio>::Index());
        const auto ratio_index = aspect_ratio_combobox->currentIndex();
        const auto ratio =
            static_cast<Settings::AspectRatio>(combobox_enumerations[ratio_index].first);

        const auto& combobox_enumerations_resolution = builder.ComboboxTranslations().at(
            Settings::EnumMetadata<Settings::ResolutionSetup>::Index());
        const auto res_index = resolution_combobox->currentIndex();
        const auto setup = static_cast<Settings::ResolutionSetup>(
            combobox_enumerations_resolution[res_index].first);

        update_aspect_ratio(ratio, setup);
    };

    connect(aspect_ratio_combobox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            update_screenshot_info);
    connect(resolution_combobox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            update_screenshot_info);

    api_combobox->setEnabled(!UISettings::values.has_broken_vulkan && api_combobox->isEnabled());
    ui->api_widget->setEnabled(
        (!UISettings::values.has_broken_vulkan || Settings::IsConfiguringGlobal()) &&
        ui->api_widget->isEnabled());

    if (Settings::IsConfiguringGlobal()) {
        ui->bg_widget->setEnabled(Settings::values.bg_red.UsingGlobal());
    }
}

void ConfigureGraphics::PopulateVSyncModeSelection(bool use_setting) {
    const Settings::RendererBackend backend{GetCurrentGraphicsBackend()};
    if (backend == Settings::RendererBackend::Null) {
        vsync_mode_combobox->setEnabled(false);
        return;
    }
    vsync_mode_combobox->setEnabled(true);

    const int current_index = //< current selected vsync mode from combobox
        vsync_mode_combobox->currentIndex();
    const auto current_mode = //< current selected vsync mode as a VkPresentModeKHR
        current_index == -1 || use_setting
            ? VSyncSettingToMode(Settings::values.vsync_mode.GetValue())
            : vsync_mode_combobox_enum_map[current_index];
    int index{};
    const int device{vulkan_device_combobox->currentIndex()}; //< current selected Vulkan device

    const auto& present_modes = //< relevant vector of present modes for the selected device or API
        backend == Settings::RendererBackend::Vulkan && device > -1 ? device_present_modes[device]
                                                                    : default_present_modes;

    vsync_mode_combobox->clear();
    vsync_mode_combobox_enum_map.clear();
    vsync_mode_combobox_enum_map.reserve(present_modes.size());
    for (const auto present_mode : present_modes) {
        const auto mode_name = TranslateVSyncMode(present_mode, backend);
        if (mode_name.isEmpty()) {
            continue;
        }

        vsync_mode_combobox->insertItem(index, mode_name);
        vsync_mode_combobox_enum_map.push_back(present_mode);
        if (present_mode == current_mode) {
            vsync_mode_combobox->setCurrentIndex(index);
        }
        index++;
    }

    if (!Settings::IsConfiguringGlobal()) {
        vsync_restore_global_button->setVisible(!Settings::values.vsync_mode.UsingGlobal());

        const Settings::VSyncMode global_vsync_mode = Settings::values.vsync_mode.GetValue(true);
        vsync_restore_global_button->setEnabled(
            ((backend == Settings::RendererBackend::OpenGL_GLSL ||
              backend == Settings::RendererBackend::OpenGL_GLASM ||
              backend == Settings::RendererBackend::OpenGL_SPIRV) &&
             (global_vsync_mode == Settings::VSyncMode::Immediate ||
              global_vsync_mode == Settings::VSyncMode::Fifo)) ||
            backend == Settings::RendererBackend::Vulkan);
    }
}

void ConfigureGraphics::UpdateVsyncSetting() const {
    const Settings::RendererBackend backend{GetCurrentGraphicsBackend()};
    if (backend == Settings::RendererBackend::Null) {
        return;
    }

    const auto mode = vsync_mode_combobox_enum_map[vsync_mode_combobox->currentIndex()];
    const auto vsync_mode = PresentModeToSetting(mode);
    Settings::values.vsync_mode.SetValue(vsync_mode);
}

void ConfigureGraphics::UpdateDeviceSelection(int device) {
    if (device == -1) {
        return;
    }
    if (GetCurrentGraphicsBackend() == Settings::RendererBackend::Vulkan) {
        vulkan_device = device;
    }
    UpdateAmdFsr4Visibility();
}

ConfigureGraphics::~ConfigureGraphics() = default;

void ConfigureGraphics::showEvent(QShowEvent* event) {
    // A running game's path settles a moment after its boot.
    vtx_hle->Refresh();
    QWidget::showEvent(event);
}

u64 ConfigureGraphics::SelectedDeviceMemory() const {
    const int device = vulkan_device_combobox->currentIndex();
    if (GetCurrentGraphicsBackend() != Settings::RendererBackend::Vulkan || device < 0 ||
        static_cast<size_t>(device) >= records.size()) {
        return 0;
    }
    return records[device].device_local_memory;
}

u64 ConfigureGraphics::SelectedMaxDeviceMemory() const {
    const int device = vulkan_device_combobox->currentIndex();
    if (GetCurrentGraphicsBackend() != Settings::RendererBackend::Vulkan || device < 0 ||
        static_cast<size_t>(device) >= records.size()) {
        return 0;
    }
    return records[device].max_device_memory;
}

void ConfigureGraphics::SetConfiguration() {}

void ConfigureGraphics::Setup(const ConfigurationShared::Builder& builder) {
    QLayout* api_layout = ui->api_widget->layout();
    QWidget* api_grid_widget = new QWidget(this);
    QVBoxLayout* api_grid_layout = new QVBoxLayout(api_grid_widget);
    api_grid_layout->setContentsMargins(0, 0, 0, 0);
    api_layout->addWidget(api_grid_widget);

    QLayout& graphics_layout = *ui->graphics_widget->layout();

    std::map<u32, QWidget*> hold_graphics;
    std::vector<QWidget*> hold_api;
    QCheckBox* frame_gen_checkbox = nullptr;
    QComboBox* frame_gen_type_combobox = nullptr;
    // The 'Graphics path' group: the path and VTX-HLE's own options.
    std::map<u32, ConfigurationShared::Widget*> hold_path;
    const auto is_path_setting = [](u32 id) {
        return id == Settings::values.graphics_path.Id() ||
               id == Settings::values.nvn_in_pass_queries.Id() ||
               id == Settings::values.nvn_pipeline_library.Id() ||
               id == Settings::values.nvn_sync_diet.Id() ||
               id == Settings::values.nvn_shader_refresh.Id();
    };
    QCheckBox* nvidia_dlss_checkbox = nullptr;
#ifdef EGLANTINE_STREAMLINE
    NvidiaDlssPanel* nvidia_dlss_panel = nullptr;
#endif

    for (const auto setting : Settings::values.linkage.by_category[Settings::Category::Renderer]) {
        if (ConfigureFrameGeneration::IsFrameGenerationSetting(setting->Id())) {
            continue;
        }
#ifndef HAS_RESHADE
        if (setting->Id() == Settings::values.post_shader_enabled.Id()) {
            continue;
        }
#endif
#ifndef EGLANTINE_STREAMLINE
        // Only builds with NVIDIA Streamline (Windows) can use it.
        if (setting->Id() == Settings::values.nvidia_dlss.Id() ||
            setting->Id() == Settings::values.nvidia_dlss_quality.Id() ||
            setting->Id() == Settings::values.nvidia_dlss_preset.Id()) {
            continue;
        }
#endif
#if !defined(_WIN32) && !defined(__linux__)
        // FSR 4 runs through AMD's runtime on Windows and the fsr4-vk port on Linux.
        if (setting->Id() == Settings::values.amd_fsr4.Id()) {
            continue;
        }
#endif

        ConfigurationShared::Widget* widget = [&]() {
            if (setting->Id() == Settings::values.hdr_reference_white.Id() ||
                setting->Id() == Settings::values.hdr_peak_luminance.Id()) {
                return builder.BuildWidget(setting, apply_funcs,
                                           ConfigurationShared::RequestType::SpinBox, true, 1.0f,
                                           nullptr, tr("nits"));
            } else if (setting->Id() == Settings::values.fsr_sharpening_slider.Id()) {
                // FSR needs a reversed slider and a 0.5 multiplier
                return builder.BuildWidget(
                    setting, apply_funcs, ConfigurationShared::RequestType::ReverseSlider, true,
                    0.5f, nullptr, tr("%", "FSR/SGSR sharpening percentage (e.g. 50%)"));
            } else if (setting->Id() == Settings::values.frame_rate_limit.Id()) {
                return builder.BuildWidget(setting, apply_funcs,
                                           ConfigurationShared::RequestType::Slider, true, 1.0f,
                                           nullptr, tr(" Hz", "Frame rate limit (e.g. 120 Hz)"));
            } else {
                return builder.BuildWidget(setting, apply_funcs);
            }
        }();

        if (widget == nullptr) {
            continue;
        }
        if (!widget->Valid()) {
            widget->deleteLater();
            continue;
        }

        if (nvidia_dlss_checkbox && (setting->Id() == Settings::values.nvidia_dlss_quality.Id() ||
                                     setting->Id() == Settings::values.nvidia_dlss_preset.Id())) {
            widget->setVisible(nvidia_dlss_checkbox->isChecked());
            connect(nvidia_dlss_checkbox, &QCheckBox::toggled, widget, &QWidget::setVisible);
        }

        if (setting->Id() == Settings::values.hdr_mode.Id() ||
            setting->Id() == Settings::values.hdr_swapchain.Id() ||
            setting->Id() == Settings::values.hdr_reference_white.Id() ||
            setting->Id() == Settings::values.hdr_peak_luminance.Id()) {
            hdr_widgets.push_back(widget);
        }

        if (setting->Id() == Settings::values.renderer_backend.Id()) {
            // Add the renderer combobox now so it's at the top
            api_grid_layout->addWidget(widget);
            api_combobox = widget->combobox;
            api_restore_global_button = widget->restore_button;
            if (!Settings::IsConfiguringGlobal()) {
                api_restore_global_button->connect(api_restore_global_button,
                                                   &QAbstractButton::clicked,
                                                   [this](bool) { UpdateAPILayout(); });
                // Detach API's restore button and place it where we want
                // Lets us put it on the side, and it will automatically scale if there's a
                // second combobox (vulkan_device)
                widget->layout()->removeWidget(api_restore_global_button);
                api_layout->addWidget(api_restore_global_button);
            }
        } else if (setting->Id() == Settings::values.vulkan_device.Id()) {
            // Keep track of vulkan_device's combobox so we can populate it
            hold_api.push_back(widget);
            vulkan_device_combobox = widget->combobox;
            vulkan_device_widget = widget;
        } else if (setting->Id() == Settings::values.vsync_mode.Id()) {
            // Keep track of vsync_mode's combobox so we can populate it
            vsync_mode_combobox = widget->combobox;

            // Since vsync is populated at runtime, we have to manually set up the button for
            // restoring the global setting.
            if (!Settings::IsConfiguringGlobal()) {
                QPushButton* restore_button =
                    ConfigurationShared::Widget::CreateRestoreGlobalButton(
                        Settings::values.vsync_mode.UsingGlobal(), widget);
                restore_button->setEnabled(true);
                widget->layout()->addWidget(restore_button);

                restore_button->connect(restore_button, &QAbstractButton::clicked,
                                        [restore_button, this](bool) {
                                            Settings::values.vsync_mode.SetGlobal(true);
                                            PopulateVSyncModeSelection(true);

                                            restore_button->setVisible(false);
                                        });

                std::function<void()> set_non_global = [restore_button, this]() {
                    Settings::values.vsync_mode.SetGlobal(false);
                    UpdateVsyncSetting();
                    restore_button->setVisible(true);
                };
                widget->combobox->connect(widget->combobox,
                                          QOverload<int>::of(&QComboBox::activated),
                                          [set_non_global]() { set_non_global(); });
                vsync_restore_global_button = restore_button;
            }
            hold_graphics.emplace(setting->Id(), widget);
        } else if (setting->Id() == Settings::values.aspect_ratio.Id()) {
            // Keep track of the aspect ratio combobox to update other UI tabs that need it
            aspect_ratio_combobox = widget->combobox;
            hold_graphics.emplace(setting->Id(), widget);
        } else if (setting->Id() == Settings::values.resolution_setup.Id()) {
            // Keep track of the resolution combobox to update other UI tabs that need it
            resolution_combobox = widget->combobox;
            hold_graphics.emplace(setting->Id(), widget);
#ifdef HAS_RESHADE
        } else if (setting->Id() == Settings::values.post_shader_enabled.Id()) {
            QPushButton* post_shader_button = new QPushButton(tr("Configure Effects..."), widget);
            post_shader_button->setVisible(widget->checkbox->isChecked());

            connect(post_shader_button, &QAbstractButton::clicked, this, [this]() {
                ConfigurePostProcessing dialog(this);
                dialog.exec();
            });
            connect(widget->checkbox, &QCheckBox::toggled, post_shader_button,
                    &QWidget::setVisible);

            QBoxLayout* row = qobject_cast<QBoxLayout*>(widget->layout());
            row->insertWidget(1, post_shader_button);

            hold_graphics.emplace(setting->Id(), widget);
#endif
#ifdef EGLANTINE_STREAMLINE
        } else if (setting->Id() == Settings::values.nvidia_dlss.Id()) {
            nvidia_dlss_checkbox = widget->checkbox;
            // NVIDIA's files and a download button under the checkbox.
            QWidget* group = new QWidget(this);
            QVBoxLayout* group_layout = new QVBoxLayout(group);
            group_layout->setContentsMargins(0, 0, 0, 0);
            group_layout->setSpacing(2);
            group_layout->addWidget(widget);
            nvidia_dlss_panel = new NvidiaDlssPanel(group);
            group_layout->addWidget(nvidia_dlss_panel);
            hold_graphics.emplace(setting->Id(), group);
#endif
        } else if (setting->Id() == Settings::values.performance_profile.Id()) {
            // The profile and what it sets on this PC, above the settings it changes.
            performance_profile_group = new QWidget(this);
            QVBoxLayout* group_layout = new QVBoxLayout(performance_profile_group);
            group_layout->setContentsMargins(0, 0, 0, 0);
            group_layout->setSpacing(2);
            group_layout->addWidget(widget);
            performance_profile_summary = new QLabel(performance_profile_group);
            performance_profile_summary->setWordWrap(true);
            performance_profile_summary->setContentsMargins(4, 0, 4, 6);
            group_layout->addWidget(performance_profile_summary);
            performance_profile_combobox = widget->combobox;
            if (performance_profile_combobox != nullptr) {
                connect(performance_profile_combobox,
                        QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                        [this](int) { UpdatePerformanceProfileSummary(); });
            }
        } else if (setting->Id() == Settings::values.amd_fsr4.Id()) {
            // AMD's files and a download button under the checkbox, shown for GPUs FSR 4 runs on.
            amd_fsr4_group = new QWidget(this);
            QVBoxLayout* group_layout = new QVBoxLayout(amd_fsr4_group);
            group_layout->setContentsMargins(0, 0, 0, 0);
            group_layout->setSpacing(2);
            group_layout->addWidget(widget);
            AmdFsr4Panel* panel = new AmdFsr4Panel(amd_fsr4_group);
            group_layout->addWidget(panel);
            panel->setVisible(widget->checkbox->isChecked());
            connect(widget->checkbox, &QCheckBox::toggled, panel, &QWidget::setVisible);
            hold_graphics.emplace(setting->Id(), amd_fsr4_group);
        } else if (setting->Id() == Settings::values.frame_gen.Id()) {
            frame_gen_checkbox = widget->checkbox;
            hold_graphics.emplace(setting->Id(), widget);
        } else if (setting->Id() == Settings::values.frame_gen_type.Id()) {
            frame_gen_type_combobox = widget->combobox;
            hold_graphics.emplace(setting->Id(), widget);
        } else if (is_path_setting(setting->Id())) {
            hold_path.emplace(setting->Id(), widget);
        } else {
            hold_graphics.emplace(setting->Id(), widget);
        }
    }

    {
        QLayout& path_layout = *ui->graphics_path_widget->layout();
        for (const auto& [id, widget] : hold_path) {
            path_layout.addWidget(widget);
        }
        // VTX-HLE's options only show while it is selected (hidden rather than disabled: a
        // disabled widget would read as using the global value).
        const auto path_it = hold_path.find(Settings::values.graphics_path.Id());
        QComboBox* const path_box = path_it != hold_path.end() ? path_it->second->combobox : nullptr;
        if (path_box != nullptr) {
            const auto find_path_widget = [&](const Settings::BasicSetting& setting) -> QWidget* {
                const auto it = hold_path.find(setting.Id());
                return it != hold_path.end() ? it->second : nullptr;
            };
            const std::array<QWidget*, 4> hle_only{
                find_path_widget(Settings::values.nvn_in_pass_queries),
                find_path_widget(Settings::values.nvn_pipeline_library),
                find_path_widget(Settings::values.nvn_sync_diet),
                find_path_widget(Settings::values.nvn_shader_refresh)};
            const auto update_path_options = [path_box, hle_only]() {
                const bool hle = static_cast<Settings::GraphicsPath>(
                                     path_box->currentData().toUInt()) ==
                                 Settings::GraphicsPath::Hle;
                for (QWidget* const widget : hle_only) {
                    if (widget != nullptr) {
                        widget->setVisible(hle);
                    }
                }
            };
            connect(path_box, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                    [update_path_options](int) { update_path_options(); });
            update_path_options();
            // The settings VTX-HLE does not apply grey out while the dropdown says VTX-HLE (and
            // no running game decides otherwise); every tab shares the Builder's VtxHleGrey.
            path_combobox = path_box;
            connect(path_box, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                    [this](int) { UpdateVtxHle(); });
        }
    }

    if (performance_profile_group != nullptr) {
        if (auto* box = qobject_cast<QBoxLayout*>(&graphics_layout)) {
            box->insertWidget(0, performance_profile_group);
        } else {
            graphics_layout.addWidget(performance_profile_group);
        }
    }
    for (const auto& [id, widget] : hold_graphics) {
        graphics_layout.addWidget(widget);
    }

#ifdef EGLANTINE_STREAMLINE
    // The panel lists DLSS Frame Generation's files too while that frame generation type is
    // chosen, and shows for it even before "Use NVIDIA DLSS" is ticked.
    if (nvidia_dlss_panel != nullptr) {
        const auto update_panel = [=] {
            const bool frame_gen =
                frame_gen_checkbox != nullptr && frame_gen_checkbox->isChecked() &&
                frame_gen_type_combobox != nullptr &&
                frame_gen_type_combobox->currentData().toUInt() ==
                    static_cast<u32>(Settings::FrameGenType::NvidiaDlssG);
            nvidia_dlss_panel->SetFrameGenWanted(frame_gen);
            nvidia_dlss_panel->setVisible(nvidia_dlss_checkbox->isChecked() || frame_gen);
        };
        update_panel();
        connect(nvidia_dlss_checkbox, &QCheckBox::toggled, nvidia_dlss_panel, update_panel);
        if (frame_gen_checkbox != nullptr) {
            connect(frame_gen_checkbox, &QCheckBox::toggled, nvidia_dlss_panel, update_panel);
        }
        if (frame_gen_type_combobox != nullptr) {
            connect(frame_gen_type_combobox, &QComboBox::currentIndexChanged, nvidia_dlss_panel,
                    update_panel);
        }
    }
#else
    // Only builds with NVIDIA Streamline (Windows) have DLSS Frame Generation.
    if (frame_gen_type_combobox != nullptr) {
        frame_gen_type_combobox->removeItem(frame_gen_type_combobox->findData(
            static_cast<u32>(Settings::FrameGenType::NvidiaDlssG)));
    }
#endif

    for (auto widget : hold_api) {
        api_grid_layout->addWidget(widget);
    }

    // Background color is too specific to build into the new system, so we manage it here
    // (3 settings, all collected into a single widget with a QColor to manage on top)
    if (Settings::IsConfiguringGlobal()) {
        apply_funcs.push_back([this](bool powered_on) {
            Settings::values.bg_red.SetValue(static_cast<u8>(bg_color.red()));
            Settings::values.bg_green.SetValue(static_cast<u8>(bg_color.green()));
            Settings::values.bg_blue.SetValue(static_cast<u8>(bg_color.blue()));
        });
    } else {
        QPushButton* bg_restore_button = ConfigurationShared::Widget::CreateRestoreGlobalButton(
            Settings::values.bg_red.UsingGlobal(), ui->bg_widget);
        ui->bg_widget->layout()->addWidget(bg_restore_button);

        bg_restore_button->connect(bg_restore_button, &QAbstractButton::clicked,
                                   [bg_restore_button, this](bool) {
                                       const int r = Settings::values.bg_red.GetValue(true);
                                       const int g = Settings::values.bg_green.GetValue(true);
                                       const int b = Settings::values.bg_blue.GetValue(true);
                                       UpdateBackgroundColorButton(QColor::fromRgb(r, g, b));

                                       bg_restore_button->setVisible(false);
                                       bg_restore_button->setEnabled(false);
                                   });

        ui->bg_button->connect(ui->bg_button, &QAbstractButton::clicked, [bg_restore_button](bool) {
            bg_restore_button->setVisible(true);
            bg_restore_button->setEnabled(true);
        });

        apply_funcs.push_back([bg_restore_button, this](bool powered_on) {
            const bool using_global = !bg_restore_button->isEnabled();
            Settings::values.bg_red.SetGlobal(using_global);
            Settings::values.bg_green.SetGlobal(using_global);
            Settings::values.bg_blue.SetGlobal(using_global);
            if (!using_global) {
                Settings::values.bg_red.SetValue(static_cast<u8>(bg_color.red()));
                Settings::values.bg_green.SetValue(static_cast<u8>(bg_color.green()));
                Settings::values.bg_blue.SetValue(static_cast<u8>(bg_color.blue()));
            }
        });
    }
}

const QString ConfigureGraphics::TranslateVSyncMode(VkPresentModeKHR mode,
                                                    Settings::RendererBackend backend) const {
    switch (mode) {
    case VK_PRESENT_MODE_IMMEDIATE_KHR:
        return (backend == Settings::RendererBackend::OpenGL_GLSL ||
                backend == Settings::RendererBackend::OpenGL_GLASM ||
                backend == Settings::RendererBackend::OpenGL_SPIRV)
                   ? tr("Off")
                   : QStringLiteral("Immediate (%1)").arg(tr("VSync Off"));
    case VK_PRESENT_MODE_MAILBOX_KHR:
        return QStringLiteral("Mailbox (%1)").arg(tr("Recommended"));
    case VK_PRESENT_MODE_FIFO_KHR:
        return (backend == Settings::RendererBackend::OpenGL_GLSL ||
                backend == Settings::RendererBackend::OpenGL_GLASM ||
                backend == Settings::RendererBackend::OpenGL_SPIRV)
                   ? tr("On")
                   : QStringLiteral("FIFO (%1)").arg(tr("VSync On"));
    case VK_PRESENT_MODE_FIFO_RELAXED_KHR:
        return QStringLiteral("FIFO Relaxed");
    default:
        return {};
    }
}

int ConfigureGraphics::FindIndex(u32 enumeration, int value) const {
    for (u32 i = 0; enumeration < combobox_translations.size() &&
                    i < combobox_translations.at(enumeration).size();
         i++)
        if (combobox_translations.at(enumeration)[i].first == u32(value))
            return i;
    return -1;
}

void ConfigureGraphics::ApplyConfiguration() {
    const bool powered_on = system.IsPoweredOn();
    for (const auto& func : apply_funcs) {
        func(powered_on);
    }

    UpdateVsyncSetting();

    Settings::RefreshNvidiaDlssRuntimeSettings();

    Settings::values.vulkan_device.SetGlobal(true);
    auto const index = Settings::EnumMetadata<Settings::RendererBackend>::Index();
    if (Settings::IsConfiguringGlobal() ||
        (!Settings::IsConfiguringGlobal() && api_restore_global_button->isEnabled())) {
        auto backend =
            index >= combobox_translations.size() ||
                    size_t(api_combobox->currentIndex()) >= combobox_translations.at(index).size()
                ? Settings::values.renderer_backend.GetValue()
                : Settings::RendererBackend(
                      combobox_translations.at(index)[api_combobox->currentIndex()].first);
        switch (backend) {
        case Settings::RendererBackend::Vulkan:
            Settings::values.vulkan_device.SetGlobal(Settings::IsConfiguringGlobal());
            Settings::values.vulkan_device.SetValue(vulkan_device_combobox->currentIndex());
            break;
        case Settings::RendererBackend::OpenGL_GLSL:
        case Settings::RendererBackend::OpenGL_SPIRV:
        case Settings::RendererBackend::OpenGL_GLASM:
        case Settings::RendererBackend::Null:
            break;
        }
    }
}

void ConfigureGraphics::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        RetranslateUI();
    }

    QWidget::changeEvent(event);
}

void ConfigureGraphics::RetranslateUI() {
    ui->retranslateUi(this);
}

void ConfigureGraphics::UpdateBackgroundColorButton(QColor color) {
    bg_color = color;

    QPixmap pixmap(ui->bg_button->size());
    pixmap.fill(bg_color);

    const QIcon color_icon(pixmap);
    ui->bg_button->setIcon(color_icon);
}

void ConfigureGraphics::UpdateAPILayout() {
    bool runtime_lock = !system.IsPoweredOn();
    bool need_global = !(Settings::IsConfiguringGlobal() || api_restore_global_button->isEnabled());
    vulkan_device = Settings::values.vulkan_device.GetValue(need_global);
    vulkan_device_widget->setEnabled(!need_global && runtime_lock);

    const auto current_backend = GetCurrentGraphicsBackend();
    const bool is_vulkan = current_backend == Settings::RendererBackend::Vulkan;
    vulkan_device_widget->setVisible(is_vulkan);
    for (auto* widget : hdr_widgets) {
        widget->setVisible(is_vulkan);
    }
    if (is_vulkan && int(vulkan_device) < vulkan_device_combobox->count()) {
        vulkan_device_combobox->setCurrentIndex(vulkan_device);
    }
    UpdateAmdFsr4Visibility();
    UpdateVtxHle();
}

void ConfigureGraphics::UpdateVtxHle() {
    // The Advanced and Extensions tabs follow the same way: the Builder's greying is shared.
    if (path_combobox == nullptr) {
        return;
    }
    vtx_hle->SetPathSelection(
        static_cast<Settings::GraphicsPath>(path_combobox->currentData().toUInt()),
        GetCurrentGraphicsBackend() == Settings::RendererBackend::Vulkan);
}

void ConfigureGraphics::UpdateAmdFsr4Visibility() {
    if (amd_fsr4_group == nullptr) {
        return;
    }
    const int device = vulkan_device_combobox->currentIndex();
    amd_fsr4_group->setVisible(GetCurrentGraphicsBackend() == Settings::RendererBackend::Vulkan &&
                               device >= 0 && static_cast<size_t>(device) < records.size() &&
                               records[device].fsr4_capable);
}

void ConfigureGraphics::RetrieveVulkanDevices() {
    vulkan_devices.clear();
    vulkan_devices.reserve(records.size());
    device_present_modes.clear();
    device_present_modes.reserve(records.size());
    for (const auto& record : records) {
        vulkan_devices.push_back(QString::fromStdString(record.name));
        device_present_modes.push_back(record.vsync_support);

        if (record.has_broken_compute) {
            expose_compute_option();
        }
    }
}

Settings::RendererBackend ConfigureGraphics::GetCurrentGraphicsBackend() const {
    const auto selected_backend = [&]() {
        auto const index = Settings::EnumMetadata<Settings::RendererBackend>::Index();
        if (!Settings::IsConfiguringGlobal() && !api_restore_global_button->isEnabled())
            return Settings::values.renderer_backend.GetValue(true);
        return index >= combobox_translations.size() || size_t(api_combobox->currentIndex()) >=
                                                            combobox_translations.at(index).size()
                   ? Settings::values.renderer_backend.GetValue()
                   : Settings::RendererBackend(
                         combobox_translations.at(index).at(api_combobox->currentIndex()).first);
    }();

    if (selected_backend == Settings::RendererBackend::Vulkan &&
        UISettings::values.has_broken_vulkan)
        return Settings::RendererBackend::OpenGL_GLSL;
    return selected_backend;
}

void ConfigureGraphics::UpdatePerformanceProfileSummary() {
    if (performance_profile_summary == nullptr || performance_profile_combobox == nullptr) {
        return;
    }
    const auto profile = static_cast<Settings::PerformanceProfile>(
        performance_profile_combobox->currentData().toUInt());
    if (profile == Settings::PerformanceProfile::Manual) {
        performance_profile_summary->setText(
            tr("Veshiru leaves resolution, video memory and texture settings exactly as you set "
               "them."));
        return;
    }
    const int device =
        vulkan_device_combobox != nullptr ? vulkan_device_combobox->currentIndex() : -1;
    const Common::HostHardware hardware = VkDeviceInfo::HostHardwareFor(
        records, device < 0 ? records.size() : static_cast<std::size_t>(device));
    const Settings::PerformanceProfile resolved = Common::ResolveProfile(hardware, profile);
    const Common::HardwareBudget budget = Common::PlanBudget(hardware, profile);

    const auto profile_name = [this](Settings::PerformanceProfile value) {
        switch (value) {
        case Settings::PerformanceProfile::Light:
            return tr("Light");
        case Settings::PerformanceProfile::Quality:
            return tr("Quality");
        default:
            return tr("Balanced");
        }
    };
    const auto gib = [](u64 bytes) { return QString::number((bytes + (u64{1} << 29)) >> 30); };

    QStringList found;
    const u32 cores = hardware.cpu_cores != 0 ? hardware.cpu_cores : hardware.cpu_threads / 2;
    if (cores != 0) {
        found << tr("%n CPU core(s)", "", static_cast<int>(cores));
    }
    if (hardware.ram_bytes != 0) {
        found << tr("%1 GB of RAM").arg(gib(hardware.ram_bytes));
    }
    if (hardware.gpu_integrated) {
        found << tr("a built-in GPU");
    } else if (hardware.vram_bytes != 0) {
        found << tr("a %1 GB GPU").arg(gib(hardware.vram_bytes));
    }

    QString resolution;
    switch (budget.resolution) {
    case Settings::ResolutionSetup::Res3_4X:
        resolution = tr("0.75x resolution");
        break;
    case Settings::ResolutionSetup::Res3_2X:
        resolution = tr("1.5x resolution");
        break;
    default:
        resolution = tr("1x resolution");
        break;
    }
    QString textures;
    switch (budget.astc_recompression) {
    case Settings::AstcRecompression::Bc1:
        textures = tr("smallest texture compression");
        break;
    case Settings::AstcRecompression::Uncompressed:
        textures = tr("uncompressed textures");
        break;
    default:
        textures = tr("compressed textures");
        break;
    }
    const QString memory = budget.vram_usage_mode == Settings::VramUsageMode::Aggressive
                               ? tr("full use of video memory")
                               : tr("room left in video memory for other programs");
    const QString sets = tr("%1, %2 and %3.").arg(resolution, textures, memory);

    QString text;
    if (profile == Settings::PerformanceProfile::Auto) {
        text = found.isEmpty() ? tr("Auto picked %1: %2").arg(profile_name(resolved), sets)
                               : tr("This PC has %1, so Auto picked %2: %3")
                                     .arg(found.join(tr(", ")), profile_name(resolved), sets);
    } else {
        text = tr("%1 sets %2").arg(profile_name(resolved), sets);
    }
    text += QLatin1Char(' ');
    text += tr("It is applied when you save, and again only if the PC or the profile changes, so "
               "what you change by hand afterwards stays.");
    performance_profile_summary->setText(text);
}
