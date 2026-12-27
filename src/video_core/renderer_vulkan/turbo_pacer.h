// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <chrono>

namespace Vulkan {

/// Paces the filler work of "Force maximum clocks" (TurboMode).
///
/// The filler keeps the graphics card from lowering its clocks while a game leaves it idle for part
/// of a frame. It used to run back to back, also while the game had the card fully busy: there the
/// clocks are up anyway and every filler took its time from the frame. How long a filler takes tells
/// the two apart: on an idle card always about the same, behind the game's work much longer.
class TurboPacer {
public:
    using Duration = std::chrono::steady_clock::duration;

    static constexpr Duration MinPause = std::chrono::microseconds{500};
    static constexpr Duration FirstBackOff = std::chrono::milliseconds{8};
    static constexpr Duration MaxBackOff = std::chrono::milliseconds{64};

    /// How long to leave the card alone after a filler that took `elapsed`.
    [[nodiscard]] Duration Next(Duration elapsed) {
        elapsed = std::max(elapsed, Duration{1});
        // The shortest recent filler is what one takes alone. It creeps up, so a filler that ran at
        // higher clocks than the card holds now does not count as the measure for good: slowly
        // while the card looks busy, or a long busy scene would pass for an idle one.
        const int creep = back_off == Duration{} ? 64 : 2048;
        idle = idle == Duration{} ? elapsed : std::min(elapsed, idle + idle / creep + Duration{1});
        if (elapsed > idle * 2 + Slack) {
            back_off = back_off == Duration{} ? FirstBackOff : std::min(back_off * 2, MaxBackOff);
            return back_off;
        }
        back_off = Duration{};
        // At most half of an idle card's time.
        return std::max(elapsed, MinPause);
    }

private:
    /// What the operating system's scheduling adds to a filler now and then.
    static constexpr Duration Slack = std::chrono::microseconds{300};

    Duration idle{};
    Duration back_off{};
};

} // namespace Vulkan
