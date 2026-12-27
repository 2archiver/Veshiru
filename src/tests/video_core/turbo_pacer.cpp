// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>

#include <catch2/catch_test_macros.hpp>

#include "video_core/renderer_vulkan/turbo_pacer.h"

using namespace std::chrono_literals;
using Vulkan::TurboPacer;

TEST_CASE("TurboPacer: an idle card gets filler work about half of the time",
          "[video_core][turbo]") {
    TurboPacer pacer;
    for (int i = 0; i < 100; ++i) {
        CHECK(pacer.Next(2ms) == 2ms);
    }
    // A short filler still leaves the thread a pause.
    CHECK(pacer.Next(10us) == TurboPacer::MinPause);
}

TEST_CASE("TurboPacer: filler work steps aside while the game has the card busy",
          "[video_core][turbo]") {
    TurboPacer pacer;
    CHECK(pacer.Next(1ms) == 1ms);
    // Behind a 12 ms frame: longer pauses each time, up to the limit.
    CHECK(pacer.Next(12ms) == TurboPacer::FirstBackOff);
    CHECK(pacer.Next(12ms) == 2 * TurboPacer::FirstBackOff);
    for (int i = 0; i < 500; ++i) { // half a minute
        (void)pacer.Next(12ms);
    }
    CHECK(pacer.Next(12ms) == TurboPacer::MaxBackOff);
    // Idle again: the clocks are held up at once.
    CHECK(pacer.Next(1ms) == 1ms);
}

TEST_CASE("TurboPacer: a card that settles at lower clocks is not taken for a busy one",
          "[video_core][turbo]") {
    TurboPacer pacer;
    (void)pacer.Next(1ms);
    TurboPacer::Duration pause{};
    for (int i = 0; i < 2000; ++i) {
        pause = pacer.Next(3ms);
    }
    CHECK(pause == 3ms);
}
