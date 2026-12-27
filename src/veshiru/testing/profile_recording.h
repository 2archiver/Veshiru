// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <QString>

class QWidget;

/// Performance recordings (Settings > Testing), which the next PGO profile is made from.
///
/// Three processes take part, so that veshiru.exe itself carries no measuring code:
///  - veshiru.exe starts a session and closes (StartSession).
///  - veshiru.exe --record-performance runs without a window of its own: it waits for that, runs
///    the recorder until it ends in any way, a crash included, and puts one zip on the desktop
///    (RunSession).
///  - veshiru-recorder.exe is the same program built with -fprofile-generate
///    (VESHIRU_PROFILE_RECORDER). It writes its counters every minute and when it closes (Recorder).
namespace Veshiru::ProfileRecording {

constexpr char SessionArgument[] = "--record-performance";

/// What a recording says about itself, next to the counters: nothing that names the user or their
/// files.
constexpr char InfoFileName[] = "recording.json";
constexpr char FinalProfileName[] = "veshiru.profraw";
constexpr char FirstPartialName[] = "partial-0.profraw";
constexpr char SecondPartialName[] = "partial-1.profraw";

/// The recorder next to this program, or an empty string where a build comes without one.
[[nodiscard]] QString RecorderPath();

/// Starts a session that takes over once this process has ended, and closes `main_window`.
bool StartSession(QWidget* main_window);

/// The session process. Returns its exit code.
int RunSession(int argc, char* argv[]);

struct PackResult {
    bool played{};
    QString zip_path;
    QString error;
};

/// Packs a finished recording's folder into one zip in `target_dir`.
[[nodiscard]] PackResult Pack(const QString& recording_dir, const QString& target_dir);

#ifdef VESHIRU_PROFILE_RECORDER
constexpr bool IsRecorder = true;
#else
constexpr bool IsRecorder = false;
#endif

/// The recorder's side. Every function does nothing in the ordinary program.
namespace Recorder {

/// False when the program was not started by a session.
[[nodiscard]] bool Begin();
void GameStarted(unsigned long long title_id, const std::string& name);
void GameStopped();
/// Writes the final counters. Call it when the emulation has stopped and no window is left.
void End();
/// Writes and packs a recording of nothing into `dir`: the release workflow checks the recorder with
/// it, on a machine without a graphics card.
int Check(const QString& dir);

} // namespace Recorder

} // namespace Veshiru::ProfileRecording
