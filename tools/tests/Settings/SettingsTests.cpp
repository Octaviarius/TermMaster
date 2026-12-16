#include <QFile>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <Termaster/Core/SaveQueue.h>
#include <Termaster/Core/Settings.h>
#include <Termaster/Core/SettingsOverlay.h>
#include <atomic>
#include <cmath>
#include <limits>
#include <memory>
#include <semaphore>
#include <yaml-cpp/yaml.h>

namespace
{
bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

QByteArray envelope(const QByteArray& content)
{
    QByteArray result("version: 1\ntype: termaster.settings\ndescription: Termaster settings\ncontent:\n");
    for (const auto& line : content.split('\n'))
    {
        result += "  " + line + '\n';
    }
    return result;
}

bool writeDocument(const QString& path, const QByteArray& content)
{
    return writeFile(path, envelope(content));
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return file.readAll();
}
} // namespace

class SettingsTests : public QObject
{
    Q_OBJECT

private:
    Q_SLOT void asynchronousSavesPreserveNewerEditsAndDurabilityBarriers()
    {
        QTemporaryDir directory;
        SaveQueue     queue;
        Settings      settings(directory.filePath("async.yaml"));
        QVERIFY(settings.setValue("value", 1));
        QVERIFY(settings.syncAsync(queue));
        QVERIFY(settings.setValue("value", 2));
        queue.flush();
        QVERIFY(settings.isDirty());
        QCOMPARE(settings.value("value").toInt(), 2);
        Settings saved(settings.filePath());
        QVERIFY(saved.load());
        QCOMPARE(saved.value("value").toInt(), 1);
        QVERIFY(settings.syncAsync(queue));
        QVERIFY(settings.setValue("value", 3));
        QVERIFY(settings.sync());
        queue.flush();
        QVERIFY(saved.load());
        QCOMPARE(saved.value("value").toInt(), 3);
        QVERIFY(!settings.isDirty());
    }

    Q_SLOT void asynchronousWritesOrderAndDrainOnDestruction()
    {
        QTemporaryDir directory;
        SaveQueue     queue;
        const auto    path = directory.filePath("ordered.yaml");
        {
            Settings settings(path);
            for (int value = 0; value < 32; ++value)
            {
                QVERIFY(settings.setValue("value", value));
                QVERIFY(settings.syncAsync(queue));
            }
        }
        Settings saved(path);
        QVERIFY(saved.load());
        QCOMPARE(saved.value("value").toInt(), 31);
    }

    Q_SLOT void asynchronousWritesRejectExternalChanges()
    {
        QTemporaryDir directory;
        SaveQueue     queue;
        QString       failure;
        queue.setErrorHandler([&](const QString& error) { failure = error; });
        Settings settings(directory.filePath("external.yaml"));
        QVERIFY(settings.setValue("value", 1));
        QVERIFY(settings.sync());
        const auto external = envelope("value: 999");
        QVERIFY(writeFile(settings.filePath(), external));
        QVERIFY(settings.setValue("value", 2));
        QVERIFY(settings.syncAsync(queue));
        queue.flush();
        QVERIFY(settings.isDirty());
        QVERIFY(failure.contains("changed externally"));
        QCOMPARE(readFile(settings.filePath()), external);
    }

    Q_SLOT void asynchronousWriteFailureRetainsDirtyOwner()
    {
        QTemporaryDir directory;
        SaveQueue     queue;
        QString       failure;
        queue.setErrorHandler([&](const QString& error) { failure = error; });
        Settings settings(directory.path());
        QVERIFY(settings.setValue("value", 1));
        QVERIFY(settings.syncAsync(queue));
        queue.flush();
        QVERIFY(settings.isDirty());
        QVERIFY(failure.contains(directory.path()));
        QVERIFY(!settings.sync());
    }

    Q_SLOT void slowSaveDrainReportsDurationAfterCompletion()
    {
        SaveQueue queue;
        bool      completed = false;
        QVERIFY(queue.enqueue(
            [] {
                QThread::msleep(2000);
                return QString {};
            },
            [&](const QString&) { completed = true; }));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Slow save queue drain in ms [0-9]+"));
        queue.flush();
        QVERIFY(completed);
    }

    Q_SLOT void saveQueueBoundsPendingWorkAndDrainsFollowupJobs()
    {
        SaveQueue                  queue;
        std::counting_semaphore<4> release(0);
        const auto                 drain   = qScopeGuard([&] {
            release.release();
            queue.flush();
        });
        std::atomic_bool           entered = false;
        QVERIFY(queue.enqueue(
            [&] {
                entered = true;
                release.acquire();
                return QString {};
            },
            {}));
        QTRY_VERIFY(entered.load());
        int completions = 0;
        for (int index = 0; index < 128; ++index)
        {
            QVERIFY(queue.enqueue([] { return QString {}; }, [&](const QString&) { ++completions; }));
        }
        QString error;
        QVERIFY(!queue.enqueue([] { return QString {}; }, {}, &error));
        QVERIFY(!error.isEmpty());
        release.release();
        queue.flush();
        QCOMPARE(completions, 128);
        bool followup = false;
        QVERIFY(queue.enqueue([] { return QString {}; },
                              [&](const QString&) {
                                  QVERIFY(queue.enqueue([] { return QString {}; },
                                                        [&](const QString&) { followup = true; }));
                              }));
        queue.flush();
        QVERIFY(followup);
    }

    Q_SLOT void saveQueueKeepsGuiResponsiveAndCompletesOnOwnerThread()
    {
        SaveQueue                  queue;
        std::counting_semaphore<4> release(0);
        std::atomic_bool           entered   = false;
        bool                       completed = false;
        const auto                 drain     = qScopeGuard([&] {
            release.release();
            queue.flush();
        });
        auto*                      owner     = QThread::currentThread();
        QVERIFY(queue.enqueue(
            [&] {
                entered = true;
                release.acquire();
                return QString {};
            },
            [&](const QString& error) {
                QCOMPARE(QThread::currentThread(), owner);
                QVERIFY(error.isEmpty());
                completed = true;
            }));
        QTRY_VERIFY(entered.load());
        bool timerFired = false;
        QTimer::singleShot(0, [&] {
            timerFired = true;
            release.release();
        });
        QTRY_VERIFY(timerFired);
        QTRY_VERIFY(completed);
    }

    Q_SLOT void runtimeReadCost()
    {
        Settings defaults(QString {});
        Settings app(QString {});
        Settings workspace(QString {});
        Settings session(QString {});
        QVERIFY(defaults.setValue("appearance/fontSize", 12));
        QVERIFY(workspace.setValue("settings/appearance/fontSize", 16));
        QVERIFY(session.setValue("objects/id/settings/appearance/color", "green"));

        SettingsOverlay application(defaults.node(""), app.node("settings"));
        SettingsOverlay project(application, workspace.node("settings"));
        SettingsOverlay active(project, session.node("settings"));
        SettingsOverlay terminal(active, session.node("objects/id/settings"));
        const auto      path = QStringLiteral("appearance/fontSize");
        QCOMPARE(terminal.value(path).toInt(), 16);

        constexpr int count = 10000;
        int           sum   = 0;
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < count; ++i)
        {
            sum += terminal.value(path).toInt();
        }

        const auto elapsed = timer.nsecsElapsed();
        QCOMPARE(sum, 16 * count);
        qInfo() << "Overlay ns/read" << elapsed / count;

        const auto key = terminal.configuration().bind(path);
        sum            = 0;
        timer.restart();
        for (int i = 0; i < count; ++i)
        {
            sum += key.get<int>();
        }

        const auto direct = timer.nsecsElapsed();
        QCOMPARE(sum, 16 * count);
        qInfo() << "Bound ns/read" << direct / count;
    }

    Q_SLOT void sharedGroupsRouteOnlyEffectiveChanges()
    {
        Settings defaults(QString {});
        Settings workspace(QString {});
        Settings document(QString {});
        QVERIFY(defaults.applyValues(
            {
                {"appearance/size",    12},
                {"appearance/font",   "A"},
                {     "input/echo", false}
        },
            {}));
        QVERIFY(workspace.setValue("settings/appearance/size", 14));
        SettingsOverlay project(defaults.node(""), workspace.node("settings"));
        SettingsOverlay session(project, document.node("settings"));
        SettingsOverlay inherited(session, document.node("objects/id/settings"));
        SettingsOverlay masked(session, document.node("objects/id2/settings"));
        SettingsOverlay partial(session, document.node("objects/id3/settings"));
        QVERIFY(masked.setValue("appearance/size", 18));
        QVERIFY(partial.setValue("appearance/font", "B"));

        auto&      service     = inherited.configuration();
        auto&      fixed       = masked.configuration();
        auto&      mixed       = partial.configuration();
        const auto size        = service.bind("appearance/size");
        const auto font        = service.bind("appearance/font");
        const auto maskedSize  = fixed.bind("appearance/size");
        const auto partialSize = mixed.bind("appearance/size");
        const auto input       = service.group("input");
        const auto old         = service.group("appearance");
        const auto blocked     = fixed.group("appearance");
        const auto revision    = fixed.revision("appearance");
        QVERIFY(old == project.configuration().group("appearance"));
        QVERIFY(old != blocked);
        QCOMPARE(service.inspect("appearance/size").distance, 2);
        QSignalSpy changes(&service, &ConfigurationService::changed);
        QSignalSpy suppressed(&fixed, &ConfigurationService::changed);

        QVERIFY(project.setValue("appearance/size", 16));
        QCOMPARE(size.get<int>(), 16);
        QCOMPARE(maskedSize.get<int>(), 18);
        QCOMPARE(partialSize.get<int>(), 16);
        QCOMPARE(partial.value("appearance/font").toString(), "B");
        QCOMPARE(old->toMap().value("size").toInt(), 14);
        QVERIFY(blocked == fixed.group("appearance"));
        QCOMPARE(fixed.revision("appearance"), revision);
        QCOMPARE(fixed.inspect("appearance/size").inherited->toInt(), 16);
        QVERIFY(input == service.group("input"));
        QVERIFY(changes.isEmpty());
        QTRY_COMPARE(changes.size(), 1);
        QVERIFY(suppressed.isEmpty());

        QVERIFY(masked.remove("appearance/size"));
        QCOMPARE(maskedSize.get<int>(), 16);
        QVERIFY(fixed.group("appearance") == service.group("appearance"));
        const auto shared = service.group("appearance");
        QVERIFY(document.setValue("objects/id2/connected", true));
        QVERIFY(masked.setValue("appearance/size", 22));
        QVERIFY(shared == service.group("appearance"));
        QVERIFY(!project.applyValues(
            {
                {     "appearance", 10},
                {"appearance/size", 11}
        },
            {}));
        QVERIFY(shared == service.group("appearance"));

        QVERIFY(document.applyValues(
            {
                {           "settings/appearance/size",  19},
                {"objects/id/settings/appearance/font", "C"}
        },
            {}));
        QCOMPARE(size.get<int>(), 19);
        QCOMPARE(font.get<QString>(), "C");
        QCOMPARE(partialSize.get<int>(), 19);
        QCOMPARE(maskedSize.get<int>(), 22);
        QTRY_COMPARE(changes.size(), 2);
        QCOMPARE(changes.last().first().toStringList(), QStringList({"appearance/font", "appearance/size"}));

        QVERIFY(inherited.setValue("appearance/size", 30));
        QVERIFY(inherited.remove("appearance/size"));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(changes.size(), 2);
    }

    Q_SLOT void registeredReadsSurviveReplacementAndExpireSafely()
    {
        QTemporaryDir   directory;
        auto            base = std::make_unique<Settings>(directory.filePath("base.yaml"));
        Settings        local(QString {});
        SettingsOverlay overlay(base->node("settings"), local.node("settings"));
        auto&           service = overlay.configuration();
        const auto      key     = service.bind("group/value");
        QVERIFY(!key.value().isValid());
        QVERIFY(writeDocument(base->filePath(), "settings: {group: {value: 1}}"));
        QVERIFY(base->load());
        QCOMPARE(key.get<int>(), 1);
        QVERIFY(!base->replaceSerialized("invalid"));
        QCOMPARE(key.get<int>(), 1);
        QVERIFY(base->replaceSerialized(envelope("settings: {group: {value: '1'}}")));
        QCOMPARE(key.value().typeId(), QMetaType::QString);
        QVERIFY(local.setValue("settings", 4));
        QVERIFY(!overlay.isValid());
        QCOMPARE(key.get<int>(42), 42);
        QVERIFY(local.remove("settings"));
        QCOMPARE(key.get<QString>(), "1");
        QVERIFY(local.setValue("settings/group/value", QVariant {}));
        QVERIFY(service.inspect("group/value").local.has_value());
        QVERIFY(!key.value(42).isValid());
        QVERIFY(local.remove("settings"));
        const auto snapshot = service.group("group");
        base.reset();
        QVERIFY(!overlay.isValid());
        QCOMPARE(key.get<int>(42), 42);
        QCOMPARE(snapshot->toMap().value("value").toString(), "1");

        ConfigurationService::Key expired;
        {
            SettingsOverlay temporary(local.node(""), local.node("test"));
            QVERIFY(temporary.setValue("foo", 123));
            expired = temporary.configuration().bind("foo");
            QCOMPARE(expired.get<int>(), 123);
        }
        QCOMPARE(expired.get<int>(42), 42);
    }

    Q_SLOT void terminalFanOutSharesInheritedBlocks()
    {
        Settings          defaults(QString {});
        Settings          document(QString {});
        const QStringList groups {"appearance", "transport", "emulation", "processing"};
        for (const auto& group : groups)
        {
            QVERIFY(defaults.setValue(group + "/value", 1));
        }
        SettingsOverlay parent(defaults.node(""), document.node("settings"));
        QVariantMap     objects;
        for (int i = 0; i < 1000; ++i)
        {
            objects.insert(QString::number(i),
                           QVariantMap {
                               {"transport", QVariantMap {{"value", i + 2}}}
            });
        }
        QVERIFY(document.setValue("objects", objects));

        QList<SettingsOverlay> terminals;
        QSet<const QVariant*>  blocks;
        for (const auto& group : groups)
        {
            blocks.insert(parent.configuration().group(group).get());
        }
        for (int i = 0; i < 1000; ++i)
        {
            terminals.append(SettingsOverlay(parent, document.node("objects/" + QString::number(i))));
            auto& service = terminals.last().configuration();
            QCOMPARE(service.revision("appearance"), 0u);
            for (const auto& group : groups)
            {
                blocks.insert(service.group(group).get());
            }
            QCOMPARE(blocks.size(), 4 + terminals.size());
        }
        QVERIFY(parent.setValue("appearance/value", 7));
        const auto appearance = parent.configuration().group("appearance");
        for (const auto& terminal : std::as_const(terminals))
        {
            QVERIFY(terminal.configuration().group("appearance") == appearance);
        }
    }

    Q_SLOT void overlayPathReadsMatchMergedValues()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        Settings                 base(directory.filePath("base.yaml"));
        Settings                 middle(directory.filePath("middle.yaml"));
        Settings                 upper(directory.filePath("upper.yaml"));
        const QList<QVariantMap> layers {{},
                                         {{"a", 7}},
                                         {{"a", QVariantMap {{"b", 11}, {"c", QVariantMap {{"d", 13}}}}}},
                                         {{"a", QVariantMap {{"b", QVariantMap {{"d", 17}}}, {"c", QVariant {}}}}}};
        const QStringList        keys {"a", "a/b", "a/b/d", "a/c", "a/c/d", "a/missing", "missing/child"};
        const QVariant           fallback  = QString("absent");
        const auto               reference = [](QVariant current, const QString& key, bool* found) {
            for (const auto& part : key.split('/'))
            {
                if (current.typeId() != QMetaType::QVariantMap)
                {
                    *found = false;
                    return QVariant {};
                }
                const auto map   = current.toMap();
                const auto entry = map.constFind(part);
                if (entry == map.cend())
                {
                    *found = false;
                    return QVariant {};
                }
                current = entry.value();
            }
            *found = true;
            return current;
        };
        const auto check = [&](const SettingsOverlay& overlay) {
            const auto merged = overlay.values();
            for (const auto& key : keys)
            {
                bool       found    = false;
                const auto expected = reference(merged, key, &found);
                QCOMPARE(overlay.contains(key), found);
                QCOMPARE(overlay.value(key, fallback), found ? expected : fallback);

                auto     scope         = overlay.node(key);
                bool     expectedValid = true;
                QVariant current       = merged;
                for (const auto& part : key.split('/'))
                {
                    if (current.typeId() != QMetaType::QVariantMap)
                    {
                        expectedValid = false;
                        break;
                    }
                    const auto map = current.toMap();
                    if (!map.contains(part))
                    {
                        current = QVariantMap {};
                        break;
                    }
                    current = map.value(part);
                }
                expectedValid = expectedValid && current.typeId() == QMetaType::QVariantMap;
                QCOMPARE(scope.isValid(), expectedValid);
                if (expectedValid)
                {
                    bool       childFound = false;
                    const auto child      = reference(current, "d", &childFound);
                    QCOMPARE(scope.contains("d"), childFound);
                    QCOMPARE(scope.value("d", fallback), childFound ? child : fallback);
                }
            }
        };

        // Reuse live views through every mixed map/scalar replacement: no cached layer snapshots.
        SettingsOverlay first(base.node("root"), middle.node("root"));
        SettingsOverlay overlay(first.node("nested"), upper.node("root"));
        for (const auto& bottom : layers)
        {
            QVERIFY(base.setValue("root/nested", bottom));
            for (const auto& center : layers)
            {
                QVERIFY(middle.setValue("root/nested", center));
                for (const auto& top : layers)
                {
                    QVERIFY(upper.setValue("root", top));
                    check(overlay);
                }
            }
        }
        QVERIFY(middle.setValue("root/nested/a", 1));
        QVERIFY(upper.setValue("root/a",
                               QVariantMap {
                                   {"child", 2}
        }));
        QVERIFY(overlay.node("a/missing/deeper").isValid());
        QVERIFY(!overlay.contains("a/b"));
        QVERIFY(upper.setValue("root/a", QVariant {}));
        QVERIFY(overlay.contains("a"));
        QVERIFY(!overlay.value("a", fallback).isValid());
        QVERIFY(!overlay.node("a").isValid());

        auto            owner = std::make_unique<Settings>(directory.filePath("borrowed.yaml"));
        SettingsOverlay borrowed(overlay, owner->node(""));
        owner.reset();
        QVERIFY(!borrowed.isValid());
        QVERIFY(!borrowed.contains("a"));
        QCOMPARE(borrowed.value("a", fallback), fallback);
    }

    Q_SLOT void roundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath("settings.yaml");
        Settings      settings(path);
        QString       error;
        QVERIFY2(settings.load(&error), qPrintable(error));
        QVERIFY(!settings.isDirty());
        QCOMPARE(settings.filePath(), path);
        const QVariantMap expected {
            {"boolean",                                      true},
            {"integer",                                        42},
            {   "real",                                      1.25},
            {   "text",                           QString("true")},
            {   "list",  QVariantList {1, QString("false"), true}},
            {"strings",                QStringList {"one", "two"}},
            {    "map", QVariantMap {{"child", QString("value")}}},
            {   "null",                               QVariant {}}
        };
        for (auto it = expected.cbegin(); it != expected.cend(); ++it)
        {
            QVERIFY2(settings.setValue("nested/" + it.key(), it.value(), &error), qPrintable(error));
        }
        QVERIFY(settings.isDirty());
        QVERIFY2(settings.sync(&error), qPrintable(error));
        QVERIFY(!settings.isDirty());

        Settings reloaded(path);
        QVERIFY2(reloaded.load(&error), qPrintable(error));
        for (auto it = expected.cbegin(); it != expected.cend(); ++it)
        {
            QVERIFY(reloaded.contains("nested/" + it.key()));
            const QVariant expectedValue = it.value().typeId() == QMetaType::QStringList ?
                                               QVariant(it.value().toList()) :
                                               it.value();
            QCOMPARE(reloaded.value("nested/" + it.key()), expectedValue);
        }
        QCOMPARE(reloaded.value("nested/text").metaType(), QMetaType::fromType<QString>());
        const QVariantMap before = reloaded.values();
        QCOMPARE(reloaded.value("absent", "fallback").toString(), QString("fallback"));
        QVERIFY(!reloaded.contains("absent"));
        QCOMPARE(reloaded.values(), before);
        QVERIFY(!reloaded.isDirty());
        QVERIFY(!reloaded.setValue("unsupported", QByteArray("bytes"), &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(reloaded.values(), before);
        QVERIFY(!reloaded.isDirty());
        QVERIFY(reloaded.remove("nested/integer", &error));
        QVERIFY(!reloaded.contains("nested/integer"));
        QVERIFY(reloaded.isDirty());
    }

    Q_SLOT void readableTypedYaml()
    {
        QTemporaryDir directory;
        const auto    path = directory.filePath("readable.yaml");
        QVERIFY(writeDocument(path,
                              "settings: {ui: {toolbarVisible: true}}\n"
                              "loaded: ['true', !!str 0012, !!float 1, 18446744073709551616]\n"));
        Settings settings(path);
        QString  error;
        QVERIFY2(settings.load(&error), qPrintable(error));
        const QString      escaped = QString::fromUtf8("Unicode: Привет ") + '\n' + '\"' + '\\' + QChar::Null;
        const QVariantList values {QString("true"),
                                   QString("false"),
                                   QString("null"),
                                   QString("0012"),
                                   QString("1.0"),
                                   QString("1e3"),
                                   QString(""),
                                   escaped,
                                   true,
                                   false,
                                   QVariant::fromValue(std::numeric_limits<qlonglong>::min()),
                                   QVariant::fromValue(std::numeric_limits<qulonglong>::max()),
                                   1.0,
                                   -0.0,
                                   std::numeric_limits<double>::max(),
                                   std::numeric_limits<double>::denorm_min(),
                                   QVariantMap {},
                                   QVariantList {},
                                   QVariant {}};
        QVERIFY2(settings.setValue("values", values, &error), qPrintable(error));
        QVERIFY2(settings.sync(&error), qPrintable(error));
        const auto bytes = readFile(path);
        QVERIFY(!bytes.contains("tag:yaml.org,2002:str"));
        QVERIFY(!bytes.contains("tag:yaml.org,2002:float"));
        QVERIFY(bytes.contains("settings:\n    ui:\n      toolbarVisible: true"));
        QVERIFY(bytes.contains("- 1.0"));
        QVERIFY(bytes.contains("- -0.0"));
        QVERIFY(bytes.contains("- 18446744073709551615"));
        QVERIFY2(settings.load(&error), qPrintable(error));
        const auto actual = settings.value("values").toList();
        QCOMPARE(actual.size(), values.size());
        for (qsizetype index = 0; index < values.size(); ++index)
        {
            QCOMPARE(actual[index].metaType(), values[index].metaType());
            QCOMPARE(actual[index], values[index]);
        }
        QVERIFY(std::signbit(actual[13].toDouble()));
        const auto loaded = settings.value("loaded").toList();
        QCOMPARE(loaded[0].metaType(), QMetaType::fromType<QString>());
        QCOMPARE(loaded[1].toString(), QString("0012"));
        QCOMPARE(loaded[2].metaType(), QMetaType::fromType<double>());
        QCOMPARE(loaded[2].toDouble(), 1.0);
        QCOMPARE(loaded[3].toString(), QString("18446744073709551616"));
        QVERIFY(settings.value("settings/ui/toolbarVisible").toBool());
    }

    Q_SLOT void documentMetadata()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString        path = directory.filePath("typed.yaml");
        const Settings::Info expected {"termaster.workspace", "Workspace settings"};
        Settings             settings(path, expected);
        QString              error;
        QVERIFY(settings.load(&error));
        QCOMPARE(settings.version(), 1);
        QCOMPARE(settings.info().type, expected.type);
        QCOMPARE(settings.info().description, expected.description);
        QVERIFY(settings.values().isEmpty());
        QVERIFY(!settings.contains("version"));
        QVERIFY(!settings.contains("type"));
        QVERIFY(!settings.contains("description"));
        QVERIFY(!settings.contains("content"));
        QVERIFY(settings.setValue("value", 1, &error));
        QVERIFY(settings.sync(&error));
        Settings wrongType(path);
        QVERIFY(!wrongType.load(&error));
        QVERIFY(settings.load(&error));
        QCOMPARE(settings.value("value").toInt(), 1);
    }

    Q_SLOT void rejectsInvalidEnvelopes()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath("invalid.yaml");
        Settings      settings(path);
        QString       error;
        const QList<QByteArray>
            invalid {"plain: settings\n",
                     "type: termaster.settings\ndescription: settings\ncontent: {}\n",
                     "version: 2\ntype: termaster.settings\ndescription: settings\ncontent: {}\n",
                     "version: '1'\ntype: termaster.settings\ndescription: settings\ncontent: {}\n",
                     "version: true\ntype: termaster.settings\ndescription: settings\ncontent: {}\n",
                     "version: 01\ntype: termaster.settings\ndescription: settings\ncontent: {}\n",
                     "version: 1\ndescription: settings\ncontent: {}\n",
                     "version: 1\ntype: other\ndescription: settings\ncontent: {}\n",
                     "version: 1\ntype: termaster.settings\ncontent: {}\n",
                     "version: 1\ntype: termaster.settings\ndescription: true\ncontent: {}\n",
                     "version: 1\ntype: termaster.settings\ndescription: 18446744073709551616\ncontent: {}\n",
                     "version: 1\ntype: termaster.settings\ndescription: 1e9999\ncontent: {}\n",
                     "version: 1\ntype: termaster.settings\ndescription: settings\n",
                     "version: 1\ntype: termaster.settings\ndescription: settings\ncontent: []\n"};
        QVERIFY(settings.setValue("retained", 9, &error));
        for (const auto& bytes : invalid)
        {
            QVERIFY(writeFile(path, bytes));
            QVERIFY(!settings.load(&error));
            QVERIFY(!error.isEmpty());
            QCOMPARE(settings.value("retained").toInt(), 9);
            QVERIFY(settings.isDirty());
        }
    }

    Q_SLOT void quotedNumericDescription()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath("metadata.yaml");
        QVERIFY(writeFile(path,
                          "version: 1\ntype: termaster.settings\n"
                          "description: '18446744073709551616'\ncontent: {}\n"));
        Settings settings(path);
        QString  error;
        QVERIFY2(settings.load(&error), qPrintable(error));
        QCOMPARE(settings.info().description, QString("18446744073709551616"));
        QVERIFY(settings.setValue("value", 1, &error));
        QVERIFY(settings.sync(&error));
        QVERIFY2(settings.load(&error), qPrintable(error));
        QCOMPARE(settings.info().description, QString("18446744073709551616"));
    }

    Q_SLOT void preservesUnknownMetadataAndContentAliases()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath("aliases.yaml");
        QVERIFY(writeFile(path,
                          "version: 1\ntype: termaster.settings\ndescription: custom description\n"
                          "vendor: &shared !vendor {value: 7, quoted: 'true'}\ncontent: *shared\n"));
        Settings settings(path);
        QString  error;
        QVERIFY(settings.load(&error));
        QCOMPARE(settings.info().description, QString("custom description"));
        QVERIFY(!settings.contains("vendor"));
        QVERIFY(settings.setValue("value", 8, &error));
        QVERIFY(settings.remove("quoted", &error));
        QVERIFY(settings.sync(&error));
        const auto document = YAML::Load(readFile(path).toStdString());
        QCOMPARE(document["vendor"]["value"].as<int>(), 7);
        QCOMPARE(QString::fromStdString(document["vendor"].Tag()), QString("!vendor"));
        QCOMPARE(QString::fromStdString(document["vendor"]["quoted"].Scalar()), QString("true"));
        QCOMPARE(document["content"]["value"].as<int>(), 8);
        QVERIFY(settings.load(&error));
        QVERIFY(!settings.contains("quoted"));
    }

    Q_SLOT void failedPersistencePreservesState()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath("settings.yaml");
        QVERIFY(writeDocument(path, "stable: 7\n"));
        Settings settings(path);
        QString  error;
        QVERIFY(settings.load(&error));
        QVERIFY(settings.setValue("pending", 9, &error));
        const QVariantMap before = settings.values();
        QVERIFY(writeFile(path, "broken: [\n"));
        QVERIFY(!settings.load(&error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(settings.values(), before);
        QVERIFY(settings.isDirty());

        const QString blockedPath = directory.filePath("blocked");
        QVERIFY(QDir().mkdir(blockedPath));
        const QString sentinel = blockedPath + "/sentinel";
        QVERIFY(writeFile(sentinel, "unchanged"));
        Settings blocked(blockedPath);
        QVERIFY(blocked.setValue("pending", 1, &error));
        QVERIFY(!blocked.sync(&error));
        QVERIFY(!error.isEmpty());
        QVERIFY(blocked.isDirty());
        QCOMPARE(blocked.value("pending").toInt(), 1);
        QCOMPARE(readFile(sentinel), QByteArray("unchanged"));
    }

    Q_SLOT void preservesUnrelatedYaml()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath("settings.yaml");
        QVERIFY(writeDocument(path, "unknown: !vendor {quoted: 'true', code: '0012', list: [a, b]}\nknown: 1\n"));
        Settings settings(path);
        QString  error;
        QVERIFY2(settings.load(&error), qPrintable(error));
        QVERIFY(settings.setValue("known", 2, &error));
        QVERIFY2(settings.sync(&error), qPrintable(error));
        const YAML::Node document = YAML::Load(readFile(path).toStdString());
        QCOMPARE(QString::fromStdString(document["content"]["unknown"].Tag()), QString("!vendor"));
        QCOMPARE(QString::fromStdString(document["content"]["unknown"]["quoted"].Scalar()), QString("true"));
        QCOMPARE(QString::fromStdString(document["content"]["unknown"]["code"].Scalar()), QString("0012"));
        QCOMPARE(document["content"]["unknown"]["list"].size(), size_t(2));
        Settings reloaded(path);
        QVERIFY(reloaded.load(&error));
        QCOMPARE(reloaded.value("unknown/quoted").metaType(), QMetaType::fromType<QString>());
        QCOMPARE(reloaded.value("unknown/code").toString(), QString("0012"));
    }

    Q_SLOT void rejectsMalformedAndBoundedDocuments()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath("settings.yaml");
        Settings      settings(path);
        QString       error;
        QVERIFY(settings.setValue("retained", 5, &error));
        const QVariantMap before = settings.values();
        QList<QByteArray> invalid {"key: [\n", "key: 1\nkey: 2\n", "a: 1\n---\nb: 2\n", "[a, b]\n"};
        invalid.append(envelope("key: 1\nkey: 2\n"));
        invalid.append(envelope("[a, b]\n"));
        invalid.append(QByteArray(4 * 1024 * 1024 + 1, ' '));
        invalid.append(envelope("deep: " + QByteArray(70, '[') + "0" + QByteArray(70, ']') + "\n"));
        QByteArray tooManyNodes("nodes: [");
        for (int i = 0; i < 100001; ++i)
        {
            tooManyNodes += "0,";
        }
        tooManyNodes += "]\n";
        invalid.append(envelope(tooManyNodes));
        for (const QByteArray& bytes : invalid)
        {
            QVERIFY(writeFile(path, bytes));
            error.clear();
            QVERIFY(!settings.load(&error));
            QVERIFY(!error.isEmpty());
            QCOMPARE(settings.values(), before);
            QVERIFY(settings.isDirty());
        }
    }

    Q_SLOT void numericTypeBoundaries()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath("numbers.yaml");
        QVERIFY(writeDocument(path, "huge: 18446744073709551616\n"));
        Settings settings(path);
        QString  error;
        QVERIFY(settings.load(&error));
        QCOMPARE(settings.value("huge").metaType(), QMetaType::fromType<QString>());
        QCOMPARE(settings.value("huge").toString(), QString("18446744073709551616"));
        QVERIFY(settings.setValue("wholeFloat", 3.0, &error));
        QVERIFY(settings.sync(&error));
        QVERIFY(settings.load(&error));
        QCOMPARE(settings.value("wholeFloat").metaType(), QMetaType::fromType<double>());
        QCOMPARE(settings.value("wholeFloat").toDouble(), 3.0);
    }

    Q_SLOT void aliasesAndDeepKeys()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath("aliases.yaml");
        QVERIFY(writeDocument(path, "other: &shared {value: false, nested: {retained: 1}}\nchanged: *shared\n"));
        Settings settings(path);
        QString  error;
        QVERIFY(settings.load(&error));
        auto changed = settings.node("changed");
        QVERIFY(changed.setValue("value", true, &error));
        QCOMPARE(settings.value("other/value").toBool(), false);
        QVERIFY(changed.remove("nested/retained", &error));
        QCOMPARE(settings.value("other/nested/retained").toInt(), 1);
        QVERIFY(settings.sync(&error));
        QVERIFY(settings.load(&error));
        QCOMPARE(settings.value("other/value").toBool(), false);
        QCOMPARE(settings.value("other/nested/retained").toInt(), 1);
        const QVariantMap before = settings.values();
        const QString     deep   = QString("a/").repeated(10000) + "value";
        QVERIFY(!settings.setValue(deep, 1, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(settings.values(), before);
        QVERIFY(!settings.isDirty());
        QVERIFY(!settings.node(deep).isValid());
        auto prefix = settings.node(QString("a/").repeated(63) + "a");
        QVERIFY(prefix.isValid());
        const QString boundary = QString("a/").repeated(63) + "value";
        QVERIFY(settings.setValue(boundary, 1, &error));
        QCOMPARE(settings.value(boundary).toInt(), 1);
        QVERIFY(settings.remove(boundary, &error));
        QVERIFY(settings.load(&error));
        QVERIFY(!prefix.setValue("b", 1, &error));
        QCOMPARE(settings.values(), before);
    }

    Q_SLOT void scopedViews()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path     = directory.filePath("settings.yaml");
        auto          settings = std::make_unique<Settings>(path);
        auto          first    = settings->node("first");
        auto          second   = settings->node("second");
        auto          nested   = first.node("nested");
        auto          root     = settings->node("");
        QVERIFY(first.isValid());
        QCOMPARE(first.path(), QString("first"));
        QVERIFY(first.values().isEmpty());
        QVERIFY(!settings->isDirty());
        QVERIFY(settings->values().isEmpty());
        QString error;
        QVERIFY(first.setValue("same", 1, &error));
        QVERIFY(second.setValue("same", 2, &error));
        QVERIFY(nested.setValue("value", 3, &error));
        QCOMPARE(root.value("first/nested/value").toInt(), 3);
        QCOMPARE(first.value("same").toInt(), 1);
        QCOMPARE(second.value("same").toInt(), 2);
        QCOMPARE(first.node("").path(), first.path());
        for (const QString& invalid : QStringList {"/bad", "bad/", "bad//key", ".", "..", "../escape", "a/../b"})
        {
            QVERIFY(!settings->node(invalid).isValid());
            QVERIFY(!first.node(invalid).isValid());
            QVERIFY(!first.setValue(invalid, 8, &error));
            QVERIFY(!error.isEmpty());
        }
        QVERIFY(!first.setValue("", 8, &error));
        QVERIFY(!first.remove("", &error));
        QVERIFY(settings->setValue("scalar", 7, &error));
        QVERIFY(!settings->node("scalar").isValid());
        QVERIFY(!settings->setValue("scalar/child", 8, &error));
        QCOMPARE(settings->value("scalar").toInt(), 7);
        QVERIFY(first.remove("same", &error));
        QVERIFY(!first.contains("same"));
        QCOMPARE(second.value("same").toInt(), 2);
        auto copy = nested;
        QVERIFY(writeDocument(path, "first: {nested: {value: 11}}\n"));
        QVERIFY(settings->load(&error));
        QCOMPARE(copy.value("value").toInt(), 11);
        QVERIFY(writeDocument(path, "first: 12\n"));
        QVERIFY(settings->load(&error));
        QVERIFY(!nested.isValid());
        QVERIFY(!nested.setValue("value", 15, &error));
        QCOMPARE(settings->value("first").toInt(), 12);
        QVERIFY(writeDocument(path, "{}\n"));
        QVERIFY(settings->load(&error));
        QVERIFY(nested.isValid());
        QVERIFY(nested.setValue("value", 16, &error));
        QCOMPARE(copy.value("value").toInt(), 16);
        settings.reset();
        QVERIFY(!copy.isValid());
        QCOMPARE(copy.value("value", 99).toInt(), 99);
        QVERIFY(copy.values().isEmpty());
        QVERIFY(!copy.contains("value"));
        QVERIFY(!copy.setValue("value", 17, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!copy.remove("value", &error));
    }
    void batchPreservesUnknownEnvelopeFields()
    {
        QTemporaryDir directory;
        const auto    path = directory.filePath("metadata.yaml");
        QVERIFY(writeFile(
            path,
            "version: 1\ntype: termaster.settings\ndescription: Custom description\nextra: {retained: true}\ncontent: {unknown: {value: 7}, prior: 1}\n"));
        Settings settings(path);
        QString  error;
        QVERIFY(settings.load(&error));
        QVERIFY(settings.applyValues(
            {
                {"new", 2}
        },
            {"prior"},
            &error));
        QVERIFY(settings.sync(&error));
        const auto document = YAML::Load(readFile(path).toStdString());
        QCOMPARE(document["description"].as<std::string>(), std::string("Custom description"));
        QVERIFY(document["extra"]["retained"].as<bool>());
        QCOMPARE(document["content"]["unknown"]["value"].as<int>(), 7);
        QVERIFY(!document["content"]["prior"].IsDefined());
    }

    void atomicPatches()
    {
        QTemporaryDir directory;
        Settings      settings(directory.filePath("settings.yaml"));
        QString       error;
        QVERIFY(settings.applyValues({}, {}, &error));
        QVERIFY(!settings.isDirty());
        QVERIFY(settings.applyValues(
            {
                {          "keep", 7},
                {"scope/original", 1},
                {         "block", 4}
        },
            {},
            &error));
        QVERIFY(settings.sync(&error));
        const auto before = settings.values();
        QVERIFY(!settings.applyValues(
            {
                {      "fresh", 2},
                {"block/child", 3}
        },
            {"keep"},
            &error));
        QCOMPARE(settings.values(), before);
        QVERIFY(!settings.isDirty());
        QVERIFY(!settings.applyValues(
            {
                {      "fresh",                   2},
                {"unsupported", QByteArray("bytes")}
        },
            {},
            &error));
        QCOMPARE(settings.values(), before);
        QVERIFY(!settings.isDirty());
        QVERIFY(!settings.applyValues(
            {
                {      "scope", 2},
                {"scope-other", 3},
                {"scope/child", 4}
        },
            {},
            &error));
        QVERIFY(!settings.applyValues(
            {
                {"keep", 2}
        },
            {"keep"},
            &error));
        QVERIFY(!settings.applyValues(
            {
                {QString("nul") + QChar::Null, 2}
        },
            {},
            &error));
        QCOMPARE(settings.values(), before);
        QVERIFY(settings.node("scope").applyValues(
            {
                {"fresh", 3}
        },
            {"original"},
            &error));
        QCOMPARE(settings.value("scope/fresh").toInt(), 3);
        QVERIFY(!settings.contains("scope/original"));
        QCOMPARE(settings.value("keep").toInt(), 7);

        Settings        overrides(directory.filePath("overrides.yaml"));
        SettingsOverlay overlay(settings.node(""), overrides.node(""));
        auto            scoped = overlay.node("scope");
        QVERIFY(scoped.applyValues(
            {
                {"fresh",  9},
                {"other", 10}
        },
            {},
            &error));
        QCOMPARE(scoped.value("fresh").toInt(), 9);
        QVERIFY(scoped.containsInherited("fresh"));
        QCOMPARE(scoped.inheritedValue("fresh").toInt(), 3);
        QVERIFY(!scoped.containsInherited("other"));
        QCOMPARE(scoped.inheritedValue("other", 77).toInt(), 77);
        QCOMPARE(settings.value("scope/fresh").toInt(), 3);
        QVERIFY(scoped.applyValues({}, {"fresh"}, &error));
        QCOMPARE(scoped.value("fresh").toInt(), 3);
        const auto overrideBefore = overrides.values();
        QVERIFY(!scoped.applyValues(
            {
                { "valid", 1},
                {"../bad", 2}
        },
            {},
            &error));
        QCOMPARE(overrides.values(), overrideBefore);

        auto owner   = std::make_unique<Settings>(directory.filePath("expired.yaml"));
        auto expired = owner->node("scope");
        owner.reset();
        QVERIFY(!expired.applyValues(
            {
                {"key", 1}
        },
            {},
            &error));
        QVERIFY(!error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(SettingsTests)
#include "SettingsTests.moc"
