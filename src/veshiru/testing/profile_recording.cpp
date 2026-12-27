// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "veshiru/testing/profile_recording.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QProgressDialog>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QWidget>

#include "common/fs/path_util.h"
#include "common/logging.h"
#include "common/scm_rev.h"
#include "notification_center.h"
#include "qt_common/util/compress.h"

#ifdef _WIN32
#include <windows.h>
#endif

#ifdef VESHIRU_PROFILE_RECORDER
extern "C" {
void __llvm_profile_set_filename(const char* name);
int __llvm_profile_write_file(void);
}
#endif

namespace Veshiru::ProfileRecording {

namespace {

constexpr char DirectoryVariable[] = "VESHIRU_RECORDING_DIR";

QString Text(const char* text) {
    return QCoreApplication::translate("ProfileRecording", text);
}

QJsonObject ReadInfo(const QString& recording_dir) {
    QFile file(QDir(recording_dir).filePath(QString::fromLatin1(InfoFileName)));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

/// Waits until the program that asked for the session has written its settings and ended.
void WaitForProcess([[maybe_unused]] qint64 pid) {
#ifdef _WIN32
    if (const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid))) {
        WaitForSingleObject(process, 5 * 60 * 1000);
        CloseHandle(process);
    }
#endif
}

} // Anonymous namespace

QString RecorderPath() {
#ifdef _WIN32
    const QString path =
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("veshiru-recorder.exe"));
#else
    const QString path =
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("veshiru-recorder"));
#endif
    return QFileInfo::exists(path) ? path : QString{};
}

bool StartSession(QWidget* main_window) {
    QProcess process;
    process.setProgram(QCoreApplication::applicationFilePath());
    process.setArguments({QString::fromLatin1(SessionArgument),
                          QString::number(QCoreApplication::applicationPid())});
#ifdef _WIN32
    // veshiru.exe is a console program; this one has nothing to print.
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags |= CREATE_NO_WINDOW;
        args->flags &= ~static_cast<unsigned long>(CREATE_NEW_CONSOLE);
    });
#endif
    if (!process.startDetached()) {
        LOG_ERROR(Frontend, "Could not start the recording session: {}",
                  process.errorString().toStdString());
        return false;
    }
    if (main_window) {
        QMetaObject::invokeMethod(main_window, &QWidget::close, Qt::QueuedConnection);
    }
    return true;
}

PackResult Pack(const QString& recording_dir, const QString& target_dir) {
    PackResult result;
    const QDir dir(recording_dir);
    const QJsonObject info = ReadInfo(recording_dir);
    result.played = !info.value(QStringLiteral("games")).toArray().isEmpty();
    if (!result.played) {
        return result;
    }

    const auto exists = [&dir](const char* name) {
        return QFileInfo(dir.filePath(QString::fromLatin1(name))).size() > 0;
    };
    if (exists(FinalProfileName)) {
        // The counters from the end hold everything the earlier files do.
        for (const auto* const name : {FirstPartialName, SecondPartialName}) {
            QFile::remove(dir.filePath(QString::fromLatin1(name)));
        }
    } else if (!exists(FirstPartialName) && !exists(SecondPartialName)) {
        result.error = Text("Veshiru closed before the first minute was saved.");
        return result;
    }

    const QString name =
        QStringLiteral("veshiru-recording-%1.zip")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    const QString zip_path = QDir(target_dir).filePath(name);
    const QtCommon::Compress::Options options{QtCommon::Compress::Options::Better};
    if (!QtCommon::Compress::compressDir(zip_path, recording_dir, options, [](auto, auto) {
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            return true;
        })) {
        result.error = Text("The file could not be written to %1.")
                           .arg(QDir::toNativeSeparators(target_dir));
        return result;
    }
    result.zip_path = zip_path;
    return result;
}

int RunSession(int argc, char* argv[]) {
    QCoreApplication::setOrganizationName(QStringLiteral("eden"));
    QCoreApplication::setApplicationName(QStringLiteral("Veshiru"));
    QApplication app(argc, argv);
    QApplication::setWindowIcon(AppIcon());
    QApplication::setQuitOnLastWindowClosed(false);
    const QString title = Text("Performance recording");

    if (argc > 2) {
        WaitForProcess(QString::fromLatin1(argv[2]).toLongLong());
    }

    const QString recorder = RecorderPath();
    const QString root =
        QDir(QString::fromStdString(Common::FS::GetEdenPathString(Common::FS::EdenPath::EdenDir)))
            .filePath(QStringLiteral("performance-recording"));
    const QString dir = QDir(root).filePath(
        QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    if (recorder.isEmpty() || !QDir().mkpath(dir)) {
        QMessageBox::warning(nullptr, title,
                             recorder.isEmpty()
                                 ? Text("veshiru-recorder.exe is missing from Veshiru's folder.")
                                 : Text("The recording's folder could not be made: %1")
                                       .arg(QDir::toNativeSeparators(dir)));
        return EXIT_FAILURE;
    }

    QProcess process;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QString::fromLatin1(DirectoryVariable), dir);
    process.setProcessEnvironment(environment);
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.setWorkingDirectory(QCoreApplication::applicationDirPath());
    process.start(recorder, QStringList{});
    if (!process.waitForStarted(60'000)) {
        QMessageBox::warning(nullptr, title,
                             Text("The recorder did not start: %1").arg(process.errorString()));
        QDir(dir).removeRecursively();
        return EXIT_FAILURE;
    }
    // Any end counts: a normal close, a crash, or the Task Manager.
    QEventLoop loop;
    QObject::connect(&process, &QProcess::finished, &loop, &QEventLoop::quit);
    if (process.state() != QProcess::NotRunning) {
        loop.exec();
    }

    PackResult result;
    {
        QProgressDialog progress(Text("Saving the recording to the desktop..."), QString{}, 0, 0);
        progress.setWindowTitle(title);
        progress.setMinimumDuration(0);
        progress.show();
        QCoreApplication::processEvents();
        const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
        result = Pack(dir, desktop.isEmpty() ? root : desktop);
        if (result.played && result.zip_path.isEmpty() && !desktop.isEmpty()) {
            // A desktop that programs may not write to (Controlled folder access).
            result = Pack(dir, root);
        }
    }

    if (!result.played) {
        QMessageBox::information(nullptr, title,
                                 Text("No game was started, so there is nothing to save."));
        QDir(dir).removeRecursively();
        return EXIT_SUCCESS;
    }
    if (result.zip_path.isEmpty()) {
        QMessageBox::warning(nullptr, title,
                             Text("The recording could not be saved. %1").arg(result.error));
        return EXIT_FAILURE;
    }
    QDir(dir).removeRecursively();

    QMessageBox done(QMessageBox::Information, title,
                     Text("Recording saved. Send this file, and the next version of Veshiru can "
                          "be built around the game you played:\n\n%1")
                         .arg(QDir::toNativeSeparators(result.zip_path)));
    const auto* const show = done.addButton(Text("Show the file"), QMessageBox::AcceptRole);
    done.addButton(QMessageBox::Close);
    done.exec();
    if (done.clickedButton() == show) {
#ifdef _WIN32
        QProcess explorer;
        explorer.setProgram(QStringLiteral("explorer.exe"));
        explorer.setNativeArguments(QStringLiteral("/select,\"%1\"")
                                        .arg(QDir::toNativeSeparators(result.zip_path)));
        explorer.startDetached();
#else
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(result.zip_path).absolutePath()));
#endif
    }
    return EXIT_SUCCESS;
}

namespace Recorder {

#ifdef VESHIRU_PROFILE_RECORDER

namespace {

using Clock = std::chrono::steady_clock;

struct Game {
    unsigned long long title_id;
    QString name;
    qint64 seconds;
};

class Writer {
public:
    explicit Writer(QString dir_) : dir{std::move(dir_)} {
        SetFile(FirstPartialName);
        thread = std::jthread([this](std::stop_token stop) { Run(stop); });
    }

    void Started(unsigned long long title_id, QString name) {
        std::scoped_lock lk{mutex};
        games.push_back({title_id, std::move(name), 0});
        started = Clock::now();
        running = true;
        WriteInfo();
    }

    void Stopped() {
        std::scoped_lock lk{mutex};
        if (running) {
            CountTime();
            running = false;
            WriteInfo();
        }
    }

    void End() {
        thread.request_stop();
        thread.join();
        Stopped();
        if (!games.empty()) {
            SetFile(FinalProfileName);
            if (__llvm_profile_write_file() != 0) {
                QFile::remove(QDir(dir).filePath(QString::fromLatin1(FinalProfileName)));
            }
        }
        // The runtime writes once more when the process ends, on top of a file that is complete.
#ifdef _WIN32
        __llvm_profile_set_filename("NUL");
#else
        __llvm_profile_set_filename("/dev/null");
#endif
    }

private:
    /// A session that ends in a crash loses this much at most.
    static constexpr std::chrono::seconds Interval{60};

    void Run(std::stop_token stop) {
        bool second = false;
        std::unique_lock lk{mutex};
        while (!cv.wait_for(lk, stop, Interval, [] { return false; })) {
            if (stop.stop_requested()) {
                return;
            }
            if (!running) {
                continue;
            }
            CountTime();
            lk.unlock();
            // Two files in turn: the older one is complete while the newer one is written.
            SetFile(second ? SecondPartialName : FirstPartialName);
            const int error = __llvm_profile_write_file();
            lk.lock();
            if (error == 0) {
                newest = second ? SecondPartialName : FirstPartialName;
                second = !second;
                WriteInfo();
            }
        }
    }

    void SetFile(const char* name) {
        // The runtime keeps no copy of a name with nothing to expand in every version.
        file = QDir::toNativeSeparators(QDir(dir).filePath(QString::fromLatin1(name)))
                   .replace(QLatin1Char('%'), QStringLiteral("%%"))
                   .toLocal8Bit();
        __llvm_profile_set_filename(file.constData());
    }

    void CountTime() {
        const auto now = Clock::now();
        games.back().seconds +=
            std::chrono::duration_cast<std::chrono::seconds>(now - started).count();
        started = now;
    }

    void WriteInfo() {
        QJsonArray list;
        for (const auto& game : games) {
            list.append(QJsonObject{
                {QStringLiteral("title_id"),
                 QStringLiteral("%1").arg(game.title_id, 16, 16, QLatin1Char('0')).toUpper()},
                {QStringLiteral("name"), game.name},
                {QStringLiteral("seconds"), game.seconds},
            });
        }
        QJsonObject info{
            {QStringLiteral("format"), 1},
            {QStringLiteral("commit"), QString::fromLatin1(Common::g_scm_rev)},
            {QStringLiteral("version"), QString::fromLatin1(Common::g_build_version)},
            {QStringLiteral("compiler"), QString::fromLatin1(Common::g_compiler_id)},
            {QStringLiteral("games"), list},
        };
        if (newest) {
            info.insert(QStringLiteral("newest_partial"), QString::fromLatin1(newest));
        }
        QSaveFile out(QDir(dir).filePath(QString::fromLatin1(InfoFileName)));
        if (out.open(QIODevice::WriteOnly)) {
            out.write(QJsonDocument(info).toJson());
            out.commit();
        }
    }

    const QString dir;
    QByteArray file;
    std::mutex mutex;
    std::condition_variable_any cv;
    std::vector<Game> games;
    Clock::time_point started{};
    bool running{};
    const char* newest{};
    std::jthread thread;
};

std::unique_ptr<Writer> writer;

} // Anonymous namespace

bool Begin() {
    const QString dir = qEnvironmentVariable(DirectoryVariable);
    if (dir.isEmpty() || !QDir(dir).exists()) {
        return false;
    }
    writer = std::make_unique<Writer>(dir);
    return true;
}

void GameStarted(unsigned long long title_id, const std::string& name) {
    if (writer) {
        writer->Started(title_id, QString::fromStdString(name));
    }
}

void GameStopped() {
    if (writer) {
        writer->Stopped();
    }
}

void End() {
    if (writer) {
        writer->End();
        writer.reset();
    }
}

int Check(const QString& dir) {
    const QString recording = QDir(dir).filePath(QStringLiteral("recording"));
    if (!QDir().mkpath(recording)) {
        return EXIT_FAILURE;
    }
    writer = std::make_unique<Writer>(recording);
    GameStarted(0, "Check");
    End();
    const PackResult result = Pack(recording, dir);
    return result.zip_path.isEmpty() ? EXIT_FAILURE : EXIT_SUCCESS;
}

#else

bool Begin() {
    return true;
}

void GameStarted(unsigned long long, const std::string&) {}

void GameStopped() {}

void End() {}

int Check(const QString&) {
    return EXIT_FAILURE;
}

#endif

} // namespace Recorder

} // namespace Veshiru::ProfileRecording
