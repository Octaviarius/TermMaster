#include "Gui/Terminal/TerminalController.h"
#include "Gui/Terminal/TerminalTabGroup.h"
#include "Terminal/TerminalDispatchQueue.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QProcess>
#include <QScrollBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <Termaster/App/App.h>
#include <Termaster/Core/CommandRegistry.h>
#include <Termaster/Core/Gui/Terminal/TerminalDisplay.h>
#include <Termaster/Core/Session.h>
#include <Termaster/Core/Workspace.h>
#include <algorithm>
#include <cstdio>
#include <source_location>
#define NOMINMAX
// clang-format off
#include <windows.h>
#include <psapi.h>
// clang-format on

namespace
{
void check(bool valid, const QString& error = {}, std::source_location at = std::source_location::current())
{
    if (!valid)
    {
        qFatal("Audit fixture failed at %u: %s", at.line(), qPrintable(error));
    }
}

double ms(const QElapsedTimer& timer)
{
    return timer.nsecsElapsed() / 1e6;
}

double cpu()
{
    FILETIME created {};
    FILETIME exited {};
    FILETIME kernel {};
    FILETIME user {};
    check(GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user));
    return ((quint64(kernel.dwHighDateTime) << 32 | kernel.dwLowDateTime)
            + (quint64(user.dwHighDateTime) << 32 | user.dwLowDateTime))
         / 1e4;
}

double memory()
{
    PROCESS_MEMORY_COUNTERS_EX counters {};
    check(GetProcessMemoryInfo(GetCurrentProcess(),
                               reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                               sizeof(counters)));
    return counters.PrivateUsage / 1048576.0;
}

QJsonArray percentiles(QList<double> samples)
{
    std::sort(samples.begin(), samples.end());
    QJsonArray result;
    for (int p : {50, 95, 99, 100})
    {
        result.append(samples.at((samples.size() * p + 99) / 100 - 1));
    }
    return result;
}

class PaintCounter final : public QObject
{
public:
    int count = 0;

protected:
    bool eventFilter(QObject*, QEvent* e) override
    {
        if (e->type() == QEvent::Paint)
        {
            ++count;
        }
        return false;
    }
};

QJsonObject stream(const QList<TerminalDisplay*>& displays, int bytes, int rounds)
{
    const QByteArray packet = QByteArray(bytes - 2, 'x') + "\r\n";
    PaintCounter     paints;
    for (auto* display : displays)
    {
        display->viewport()->installEventFilter(&paints);
    }

    const bool            queued = qEnvironmentVariableIsSet("TERMASTER_AUDIT_QUEUED");
    TerminalDispatchQueue queue;
    QList<double>         gaps;
    QVector<int>          delivered(displays.size());
    QList<double>         receive;
    QList<double>         total;
    QList<double>         dispatch;
    QJsonArray            samples;
    QElapsedTimer         elapsed;
    QElapsedTimer         step;
    const auto            start = cpu();
    elapsed.start();
    for (int i = 0; i < rounds; ++i)
    {
        double latency = -1;
        step.start();
        if (queued)
        {
            int           remaining = displays.size();
            QElapsedTimer beat;
            beat.start();
            for (int view = 0; view < displays.size(); ++view)
            {
                queue.post(displays[view], [&, view, i] {
                    check(delivered[view]++ == i);
                    displays[view]->receive(packet);
                    --remaining;
                });
            }
            while (remaining)
            {
                QTimer::singleShot(0, &queue, [&] {
                    gaps.append(ms(beat));
                    beat.restart();
                    if (latency < 0)
                    {
                        latency = ms(step);
                    }
                });
                QApplication::processEvents();
            }
            check(latency >= 0);
        }
        else
        {
            QTimer::singleShot(0, qApp, [&] { latency = ms(step); });
            for (auto* display : displays)
            {
                display->receive(packet);
            }
        }
        receive.append(ms(step));
        QApplication::processEvents();
        QApplication::processEvents();
        check(latency >= 0);
        dispatch.append(latency);
        total.append(ms(step));
        if ((i + 1) % 100 == 0)
        {
            samples.append(memory());
        }
    }
    const auto wall = ms(elapsed);
    const auto used = cpu() - start;
    return {
        {             "tabs",                       int(displays.size())},
        {            "bytes",                                      bytes},
        {           "rounds",                                     rounds},
        {           "paints",                               paints.count},
        {        "receiveMs",                       percentiles(receive)},
        {       "dispatchMs",                      percentiles(dispatch)},
        {"queuedHeartbeatMs", queued ? percentiles(gaps) : QJsonArray {}},
        {          "packets",              int(displays.size()) * rounds},
        {           "turnMs",                         percentiles(total)},
        {           "wallMs",                                       wall},
        {            "cpuMs",                                       used},
        {       "privateMiB",                                    samples}
    };
}

void inspect(QMainWindow& window, QJsonObject& report)
{
    QJsonObject menus;
    for (auto* action : window.menuBar()->actions())
    {
        if (!action->menu())
        {
            continue;
        }
        QJsonArray items;
        for (auto* item : action->menu()->actions())
        {
            if (!item->isSeparator() && item->isVisible())
            {
                items.append(QJsonArray {item->text(), item->shortcut().toString(), item->isEnabled()});
            }
        }
        menus.insert(action->text(), items);
    }
    report.insert("menus", menus);
    QJsonArray buttons;
    for (auto* button : window.findChildren<QToolButton*>())
    {
        if (button->isVisible())
        {
            buttons.append(QJsonArray {button->toolTip(),
                                       button->width(),
                                       button->height(),
                                       button->isEnabled(),
                                       int(button->focusPolicy())});
        }
    }
    report.insert("buttons", buttons);
}

QJsonArray catalog(App& app)
{
    QJsonArray rows;
    QString    error;
    int        count = 0;
    for (int target : {1, 10, 50, 100})
    {
        while (count < target)
        {
            ++count;
            check(app.createSession(QString("Session %1").arg(count), &error), error);
        }
        check(app.workspace()->sessionIds().size() == target);
        for (const auto& id : {QString("Session.Open"), QString("Session.New")})
        {
            auto* command = app.commands().find(id);
            check(command && !command->actions().isEmpty(), id);
            auto* action = command->actions().first();
            check(action->isEnabled());
            QJsonArray timings;
            for (int i = 0; i < 6; ++i)
            {
                QApplication::processEvents();
                QElapsedTimer timer;
                bool          observed = false;
                QTimer::singleShot(0, &app, [&] {
                    auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                    check(dialog);
                    timings.append(ms(timer));
                    observed = true;
                    dialog->reject();
                });
                timer.start();
                action->trigger();
                check(observed);
            }
            rows.append(QJsonObject {
                {  "count",   count},
                {"command",      id},
                {"modalMs", timings}
            });
        }
    }
    return rows;
}

// Walk the default process heap only in the separate allocation probe.
// Never allocate, log or invoke Qt while holding its lock.
QJsonObject heapProfile()
{
    auto               heap = GetProcessHeap();
    PROCESS_HEAP_ENTRY entry {};
    quint64            counts[5] {};
    quint64            bytes[5] {};
    check(HeapLock(heap));
    while (HeapWalk(heap, &entry))
    {
        if (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY)
        {
            const auto size = entry.cbData;
            const auto bin  = size <= 64 ? 0 : size <= 256 ? 1 : size <= 1024 ? 2 : size <= 4096 ? 3 : 4;
            ++counts[bin];
            bytes[bin] += size;
        }
    }
    const auto status = GetLastError();
    check(HeapUnlock(heap));
    check(status == ERROR_NO_MORE_ITEMS);

    QJsonArray buckets;
    for (int i = 0; i < 5; ++i)
    {
        buckets.append(QJsonArray {qint64(counts[i]), qint64(bytes[i])});
    }
    return {
        {      "busy",  buckets},
        {"privateMiB", memory()}
    };
}

qint64 activeMs()
{
    ULONGLONG ticks = 0;
    check(QueryUnbiasedInterruptTime(&ticks));
    return qint64(ticks / 10000);
}

void soak(const QList<TerminalDisplay*>& displays, QJsonObject& report)
{
    QFile      log(qEnvironmentVariable("TERMASTER_AUDIT_JOURNAL"));
    const bool journal = !log.fileName().isEmpty();
    const int  seconds = qEnvironmentVariable("TERMASTER_AUDIT_SECONDS", "90").toInt();
    check(seconds > 0 && seconds <= 86400 && (journal || seconds <= 90));
    if (journal)
    {
        check(log.open(QIODevice::WriteOnly | QIODevice::NewOnly), log.errorString());
    }

    QJsonArray runs;
    const auto start   = activeMs();
    qint64     blocks  = 0;
    qint64     elapsed = 0;
    while (elapsed < seconds * 1000)
    {
        auto run = stream(displays, 4096, 250);
        elapsed  = activeMs() - start;
        run.insert("history", displays.first()->historyLineCount());
        run.insert("elapsedMs", elapsed);
        ++blocks;
        if (journal)
        {
            run.insert("block", blocks);
            const auto line = QJsonDocument(run).toJson(QJsonDocument::Compact) + '\n';
            check(log.write(line) == line.size() && log.flush(), log.errorString());
        }
        else
        {
            runs.append(run);
        }
    }
    if (!journal)
    {
        report.insert("soak", runs);
    }
    report.insert("blocks", blocks);
    report.insert("activeMs", elapsed);
}

void exercise(App& app, const Path& file, QJsonObject& report)
{
    auto&   controller = static_cast<TerminalController&>(app.pluginHost());
    QString error;
    auto&   window = app.mainWindow();
    window.resize(1100, 760);
    const auto layoutCapture = qEnvironmentVariable("TERMASTER_AUDIT_LAYOUT");
    if (!layoutCapture.isEmpty())
    {
        TerminalDisplay display;
        display.resize(1100, 760);
        display.show();
        display.clearFocus();
        display.receive(QByteArray("\x1b[?25l")
                        + QByteArray("Sample \x1b[31mred\x1b[0m \xe7\x95\x8c e\xcc\x81 "
                                     "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ\r\n")
                              .repeated(200));
        QApplication::processEvents();
        auto* viewport = display.viewport();
        auto  image    = viewport->grab().toImage();
        for (bool miss : {false, true})
        {
            auto* bar = display.verticalScrollBar();
            check(bar->maximum() > display.terminalSize().height());
            const auto start = cpu();
            for (int i = 0; i < 400; ++i)
            {
                if (miss)
                {
                    bar->setValue(i % 2 ? bar->maximum() : 0);
                }
                viewport->render(&image);
            }
            report.insert(miss ? "missCpuMs" : "warmCpuMs", cpu() - start);
        }
        display.selectAll();
        check(viewport->grab().save(layoutCapture));
        return;
    }
    check(app.createWorkspace(file, "Audit", &error), error);
    if (qEnvironmentVariableIsSet("TERMASTER_AUDIT_CATALOG"))
    {
        report.insert("catalog", catalog(app));
        check(app.closeWorkspace(&error), error);
        return;
    }
    check(app.createSession("Synthetic", &error), error);
    report.insert("cellBytes", int(sizeof(TerminalScreen::Cell)));
    QJsonArray workloads;
    QJsonArray lifecycle;
    for (int n : {1, 8, 32})
    {
        QJsonObject row {
            {"tabs", n}
        };
        auto time = [&](QString key, auto work) {
            QElapsedTimer timer;
            timer.start();
            const bool ok = work();
            check(ok, key + error);
            row.insert(key, ms(timer));
        };
        auto add = [&] {
            QVariantMap settings {
                {"transport", QVariantMap {{"portName", "COM_TERMASTER_AUDIT_UNUSED"}}}
            };
            if (qEnvironmentVariableIsSet("TERMASTER_AUDIT_SHORT_HISTORY"))
            {
                settings.insert("appearance",
                                QVariantMap {
                                    {"scrollbackLines", 1000}
                });
            }
            return app.createTerminal("serial", settings, QString("Test %1").arg(app.terminalIds().size()), &error);
        };
        while (app.terminalIds().size() < n)
        {
            check(add(), error);
        }
        QApplication::processEvents();
        time("saveSession", [&] { return app.saveSession(&error); });
        time("saveWorkspace", [&] { return app.saveWorkspace(&error); });
        time("closeWorkspace", [&] { return app.closeWorkspace(&error); });
        time("restore", [&] { return app.openWorkspace(file, &error) && app.terminalIds().size() == n; });
        QApplication::processEvents();
        if (qEnvironmentVariableIsSet("TERMASTER_AUDIT_SESSIONS"))
        {
            check(app.session());
            const auto id = app.session()->id();
            time("closeSession", [&] { return app.closeSession(&error); });
            time("openSession", [&] { return app.openSession(id, &error) && app.terminalIds().size() == n; });
            check(app.closeWorkspace(&error), error);

            const auto    directory  = QCoreApplication::applicationDirPath();
            const auto    executable = directory + "/ApplicationProfile.exe";
            QTemporaryDir child;
            check(child.isValid());
            const auto data   = child.filePath("data");
            const auto output = child.filePath("profile.json");
            QFile      marker(file.parent().join(".profile-copy").toString());
            check(marker.open(QIODevice::WriteOnly));
            marker.close();
            QProcess profile;
            auto     env = QProcessEnvironment::systemEnvironment();
            for (const auto& key : env.keys())
            {
                if (key.startsWith("TERMASTER_PROFILE_"))
                {
                    env.remove(key);
                }
            }
            env.insert("TERMASTER_PROFILE_RESTORED_STARTUP", "1");
            env.insert("TERMASTER_PROFILE_CLOSE_ONLY", "1");
            profile.setProcessEnvironment(env);
            const auto run = [&](QStringList args) {
                profile.start(executable, args);
                check(profile.waitForFinished(30000) && profile.exitCode() == 0,
                      QString::fromUtf8(profile.readAllStandardError()));
            };
            run({"--prepare-fixture", file.toString(), data, "--restored-startup"});
            run({file.toString(), data, directory + "/plugin", output});
            QFile results(output);
            check(results.open(QIODevice::ReadOnly));
            auto records = QJsonDocument::fromJson(results.readAll()).object().value("measurements").toArray();
            check(!records.isEmpty());
            for (auto record : records)
            {
                check(record.toObject().value("ok").toBool(), record.toObject().value("stage").toString());
            }
            row.insert("restart", records);
            lifecycle.append(row);
            check(app.openWorkspace(file, &error), error);
            continue;
        }
        auto* group = controller.terminalGroup(app.selectedTerminal());
        check(group && group->tabs().count() == n);
        auto&                   tabs = group->tabs();
        QList<TerminalDisplay*> displays;
        for (int i = 0; i < n; ++i)
        {
            auto* display = tabs.widget(i)->findChild<TerminalDisplay*>();
            check(display);
            displays.append(display);
        }
        if (n > 1)
        {
            QList<double> times;
            for (int i = 0; i < 101; ++i)
            {
                QElapsedTimer t;
                t.start();
                tabs.setCurrentIndex(i % n);
                QApplication::processEvents();
                if (i)
                {
                    times.append(ms(t));
                }
            }
            row.insert("switchMs", percentiles(times));
        }
        if (n == 1)
        {
            inspect(window, report);
            if (qEnvironmentVariableIsSet("TERMASTER_AUDIT_SOAK"))
            {
                soak(displays, report);
                check(app.closeWorkspace(&error), error);
                QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                report.insert("closedMiB", memory());
                return;
            }
        }
        const bool allocations = qEnvironmentVariableIsSet("TERMASTER_AUDIT_HEAP");
        if (allocations)
        {
            row.insert("beforeHeap", heapProfile());
        }
        row.insert("beforeMiB", memory());
        for (int bytes : {64, 4096})
        {
            workloads.append(stream(displays, bytes, 200));
        }
        row.insert("history", displays.first()->historyLineCount());
        if (n > 1)
        {
            QList<double> times;
            for (int i = 1; i <= 100; ++i)
            {
                QElapsedTimer t;
                t.start();
                tabs.setCurrentIndex((tabs.currentIndex() + 1) % n);
                QApplication::processEvents();
                times.append(ms(t));
            }
            row.insert("loadedSwitchMs", percentiles(times));
        }
        row.insert("columns", displays.first()->terminalSize().width());
        row.insert("afterMiB", memory());
        if (allocations)
        {
            row.insert("afterHeap", heapProfile());
        }
        time("add", add);
        // The selected-view command requires an active window after workspace restoration.
        window.activateWindow();
        QElapsedTimer focus;
        focus.start();
        while (!window.isActiveWindow() && focus.elapsed() < 2000)
        {
            QApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        check(window.isActiveWindow());
        time("close", [&] {
            controller.closeSelectedTerminal();
            return app.terminalIds().size() == n;
        });
        QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        if (qEnvironmentVariableIsSet("TERMASTER_AUDIT_CLOSE"))
        {
            QList<double> gaps;
            QElapsedTimer beat;
            QTimer        heartbeat;
            QObject::connect(&heartbeat, &QTimer::timeout, &heartbeat, [&] {
                gaps.append(ms(beat));
                beat.restart();
            });
            heartbeat.start(1);
            beat.start();
            time("secondClose", [&] {
                QEventLoop loop;
                QObject::connect(&app, &App::workspaceChanged, &loop, &QEventLoop::quit);
                QTimer::singleShot(5000, &loop, &QEventLoop::quit);
                app.commands().find("Workspace.Close")->actions().first()->trigger();
                if (app.workspace())
                {
                    loop.exec();
                }
                return !app.workspace();
            });
            gaps.append(ms(beat));
            row.insert("closeHeartbeatMs", percentiles(gaps));
        }
        else
        {
            time("secondClose", [&] { return app.closeWorkspace(&error); });
        }
        time("secondRestore", [&] { return app.openWorkspace(file, &error); });
        row.insert("afterRestore", int(app.terminalIds().size()));
        lifecycle.append(row);
        fprintf(stderr, "Finished %d tabs\n", n);
    }
    report.insert("stream", workloads);
    report.insert("lifecycle", lifecycle);
    check(app.closeWorkspace(&error), error);
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QApplication::processEvents();
    report.insert("closedMiB", memory());
}
} // namespace

int main(int argc, char** argv)
{
    QTemporaryDir fixture;
    check(fixture.isValid());
    QElapsedTimer timer;
    timer.start();
    App         app(argc, argv, {fixture.filePath("data"), {}});
    QJsonObject report {
        {"constructMs", ms(timer)}
    };
    QTimer::singleShot(0, &app, [&] {
        report.insert("loopMs", ms(timer));
        check(!app.workspace());
        report.insert("emptyMiB", memory());
        exercise(app, Path(fixture.filePath("Audit.termaster")), report);
        puts(QJsonDocument(report).toJson().constData());
        app.mainWindow().close();
    });
    return app.run();
}
