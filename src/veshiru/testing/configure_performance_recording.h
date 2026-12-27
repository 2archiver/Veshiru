// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QWidget>

class QGroupBox;
class QLabel;
class QPushButton;

namespace Core {
class System;
}

/// Settings > Testing > Performance recording: starts a recording session (profile_recording.h).
class ConfigurePerformanceRecording : public QWidget {
    Q_OBJECT

public:
    explicit ConfigurePerformanceRecording(const Core::System& system, QWidget* parent = nullptr);

private:
    void changeEvent(QEvent* event) override;
    void RetranslateUI();
    void Start();

    const bool game_running;
    const bool has_recorder;

    QGroupBox* group;
    QLabel* about;
    QLabel* steps;
    QLabel* status;
    QPushButton* start;
};
