// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "veshiru/testing/configure_performance_recording.h"

#include <QDialog>
#include <QEvent>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include "core/core.h"
#include "veshiru/testing/profile_recording.h"

ConfigurePerformanceRecording::ConfigurePerformanceRecording(const Core::System& system,
                                                             QWidget* parent)
    : QWidget(parent), game_running{system.IsPoweredOn()},
      has_recorder{!Veshiru::ProfileRecording::IsRecorder &&
                   !Veshiru::ProfileRecording::RecorderPath().isEmpty()},
      group{new QGroupBox(this)}, about{new QLabel(group)}, steps{new QLabel(group)},
      status{new QLabel(group)}, start{new QPushButton(group)} {
    for (auto* const label : {about, steps, status}) {
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
    }

    auto* const contents = new QVBoxLayout(group);
    contents->addWidget(about);
    contents->addWidget(steps);
    contents->addWidget(start, 0, Qt::AlignLeft);
    contents->addWidget(status);

    auto* const layout = new QVBoxLayout(this);
    layout->addWidget(group);
    layout->addStretch();

    start->setEnabled(has_recorder && !game_running);
    connect(start, &QPushButton::clicked, this, &ConfigurePerformanceRecording::Start);
    RetranslateUI();
}

void ConfigurePerformanceRecording::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        RetranslateUI();
    }
    QWidget::changeEvent(event);
}

void ConfigurePerformanceRecording::RetranslateUI() {
    setAccessibleName(tr("Performance Recording"));
    group->setTitle(tr("Performance recording"));
    about->setText(tr("Records which parts of Veshiru work hardest in the games you play, so the "
                      "next version can be built to run those faster."));
    steps->setText(tr("1. Press Start. Veshiru closes and opens again, ready to record.\n"
                      "2. Play for about ten minutes. Games run slower than usual while recording.\n"
                      "3. Close Veshiru. One zip file appears on your desktop: send that."));
    start->setText(tr("Start recording"));

    if (Veshiru::ProfileRecording::IsRecorder) {
        status->setText(tr("Recording now. Close Veshiru when you are done playing."));
    } else if (!has_recorder) {
        status->setText(tr("This copy of Veshiru came without the recorder (veshiru-recorder.exe)."));
    } else if (game_running) {
        status->setText(tr("Stop the running game first."));
    } else {
        status->setText(tr("The file holds counts of Veshiru's own code, its version, and which "
                           "game ran for how long. No keys, saves, game files or personal details."));
    }
}

void ConfigurePerformanceRecording::Start() {
    auto* const dialog = qobject_cast<QDialog*>(window());
    if (!Veshiru::ProfileRecording::StartSession(dialog ? dialog->parentWidget() : window())) {
        QMessageBox::warning(this, tr("Performance recording"),
                             tr("The recording could not be started."));
        return;
    }
    if (dialog) {
        dialog->reject();
    }
}
