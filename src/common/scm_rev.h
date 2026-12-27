// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: 2014 Citra Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace Common {

extern const char g_scm_rev[];
extern const char g_scm_branch[];
extern const char g_scm_desc[];
extern const char g_build_name[];
extern const char g_build_date[];
extern const char g_build_fullname[];
extern const char g_build_version[];
extern const char g_display_version[];
extern const char g_build_flavour[];
extern const char g_build_label[];
extern const char g_build_id[];
extern const char g_build_release_tag[];
extern const char g_build_release_platform[];
extern const char g_build_bug_report_url[];
extern const char g_title_bar_format_idle[];
extern const char g_title_bar_format_running[];
extern const char g_shader_cache_version[];
extern const char g_compiler_id[];

/// "3.4.0 (Windows, clang-cl)": the version and flavour, for messages that name the build.
[[nodiscard]] inline std::string BuildDisplayName() {
    return std::string{g_display_version} + " (" + g_build_flavour + ")";
}

extern const bool g_is_dev_build;
extern const bool g_is_nightly_build;
/// The build uses a PGO profile and names itself veshiru-pgo in the window title.
extern const bool g_is_pgo_build;

extern const char g_build_auto_update_website[];
extern const char g_build_auto_update_api_path[];
extern const char g_build_auto_update_repo[];
extern const char g_build_auto_update_stable_api[];
extern const char g_build_auto_update_stable_repo[];

} // namespace Common
