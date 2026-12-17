#include "ApplicationElevation.h"

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <Termaster/App/App.h>
#include <Termaster/Core/Path.h>
#include <Termaster/Core/Plugin/PluginHost.h>
#include <Termaster/Core/Terminal/SerialDevice.h>
#include <qt_windows.h>

/** Manual Windows acceptance only. Never register with CTest. */
int main(int argc, char** argv)
{
    using Level     = ApplicationElevation::Level;
    using Privilege = SerialDevice::Privilege;

    const auto level = ApplicationElevation::level();
    const bool start = argc == 2 && QByteArray(argv[1]) == "--interactive-uac" && level == Level::Standard;
    wchar_t    file[MAX_PATH] {};
    const auto size = GetModuleFileNameW(nullptr, file, MAX_PATH);
    if (!size || size >= MAX_PATH)
    {
        return 2;
    }

    const auto base = QFileInfo(QString::fromWCharArray(file)).absoluteDir();
    QString    path;
    if (start)
    {
        QTemporaryDir run(base.filePath("UacTest-XXXXXX"));
        if (!run.isValid())
        {
            return 2;
        }
        run.setAutoRemove(false);
        path = run.path();
    }
    else
    {
        QStringList args;
        for (int i = 0; i < argc; ++i)
        {
            args.append(QString::fromLocal8Bit(argv[i]));
        }
        const auto      request = ApplicationElevation::resume(args, level);
        const QFileInfo workspace(request.workspace);
        const auto      dir = workspace.absoluteDir();
        if (workspace.fileName() != "Test.termaster" || !dir.dirName().startsWith("UacTest-")
            || dir.canonicalPath() != base.canonicalPath() + "/" + dir.dirName())
        {
            return 2;
        }
        path = dir.absolutePath();
    }

    App   app(argc, argv, {path + "/data", base.filePath("fixture")});
    QFile report(path + "/result.txt");
    if (!report.open(QIODevice::WriteOnly | QIODevice::Append))
    {
        return 2;
    }
    auto record = [&](const QByteArray& text) {
        report.write(text + "\n");
        report.flush();
    };
    record(start ? "Standard application" : "Elevated application");
    QTimer::singleShot(0, &app, [&] {
        auto&   host = app.pluginHost();
        QString error;
        auto    create = [&](bool admin) {
            const QVariantMap transport {
                {           "program", qEnvironmentVariable("SystemRoot") + "/System32/cmd.exe"},
                {         "arguments",                                 QStringList {"/d", "/q"}},
                {"runAsAdministrator",                                                    admin}
            };
            return app.createTerminal("console",
                                      {
                                          {"transport", transport}
            },
                                      admin ? "Administrator" : "Standard",
                                      &error);
        };
        auto verify = [&](Privilege privilege, int count) {
            return QTest::qWaitFor(
                [&] {
                    auto* device = host.selectedDevice("console");
                    return device && device->state() == SerialDevice::State::Open
                        && device->shellPrivilege() == privilege
                        && app.mainWindow().findChildren<QLabel*>("terminalAdministrator").size() == count;
                },
                8000);
        };
        auto stop = [&] {
            host.disconnectSelectedTerminal();
            return QTest::qWaitFor(
                [&] {
                    auto* device = host.selectedDevice("console");
                    return device && device->state() == SerialDevice::State::Closed
                        && device->shellPrivilege() == Privilege::Unknown;
                },
                5000);
        };
        auto fail = [&](QByteArray message) {
            record("FAIL " + message + " " + error.toUtf8());
            app.mainWindow().grab().save(path + "/Failure.png");
            app.exit(1);
        };

        app.mainWindow().activateWindow();
        if (!QTest::qWaitFor([&] { return app.activeWindow() == &app.mainWindow(); }, 5000))
        {
            return fail("activate test window");
        }
        if (start)
        {
            if (!app.createWorkspace(Path(path + "/Test.termaster"), "UAC probe", &error)
                || !app.createSession("Console check", &error) || !create(false))
            {
                return fail("fixture");
            }
            host.connectSelectedTerminal();
            if (!verify(Privilege::Standard, 0) || !stop())
            {
                return fail("standard launch");
            }
            record("Standard shell opened and stopped");
            if (!create(true))
            {
                return fail("administrator fixture");
            }
            record("Requesting interactive approval");
            QTimer::singleShot(100, &app, [&] {
                auto* box = qobject_cast<QMessageBox*>(app.activeModalWidget());
                if (box && box->windowTitle() == "Restart as administrator")
                {
                    box->button(QMessageBox::Yes)->click();
                }
            });
            host.connectSelectedTerminal();
            QTimer::singleShot(500, &app, [&] {
                app.mainWindow().activateWindow();
                if (!QTest::qWaitFor([&] { return app.activeWindow() == &app.mainWindow(); }, 3000))
                {
                    record("FAIL reactivating window");
                    app.exit(1);
                    return;
                }
                auto* device = app.pluginHost().selectedDevice("console");
                if (!device || device->state() != SerialDevice::State::Closed
                    || app.pluginHost().connectionRequested("console") || !app.session())
                {
                    record("FAIL after refusal");
                    app.exit(1);
                    return;
                }
                app.mainWindow().grab().save(path + "/Refused.png");
                record("No relaunch. Original session intact and disconnected");
                app.exit(3);
            });
            return;
        }

        if (!app.session() || app.terminalIds().size() != 2 || !verify(Privilege::Administrator, 1)
            || !app.mainWindow().windowTitle().contains("[Administrator]"))
        {
            return fail("session recovery or elevated shell");
        }
        record("Session restored with elevated shell and shield");
        if (!create(false))
        {
            return fail("second standard fixture");
        }
        host.connectSelectedTerminal();
        if (!verify(Privilege::Standard, 1))
        {
            return fail("standard shell in administrator application");
        }
        record("Standard shell open alongside administrator shell");
        app.mainWindow().grab().save(path + "/Mixed.png");
        if (!create(true))
        {
            return fail("second administrator fixture");
        }
        host.connectSelectedTerminal();
        if (!verify(Privilege::Administrator, 2) || !stop()
            || !QTest::
                   qWaitFor([&] { return app.mainWindow().findChildren<QLabel*>("terminalAdministrator").size() == 1; },
                            2000))
        {
            return fail("repeat launch and stop");
        }
        record("PASS repeated administrator launch and shield removal");
        app.exit(0);
    });
    return app.run();
}
