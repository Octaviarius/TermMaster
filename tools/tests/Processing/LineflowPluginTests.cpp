#include "ProcessorTestHost.h"

#include <QLibrary>
#include <QTemporaryDir>
#include <QtTest>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <Termaster/Core/Plugin/PluginManager.h>
#include <Termaster/Core/Processing/NativeProcessors.h>
#include <Termaster/Core/Processing/ThreadedProcessor.h>

class LineflowPluginTests final : public QObject
{
    Q_OBJECT
private slots:
    void producerAckAndDeclaredChildRetireBeforeUnload()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto source = qEnvironmentVariable("LINEFLOW_PLUGIN_PATH", NODE_PLUGIN);
        const auto path   = directory.filePath("plugin/" + QFileInfo(source).fileName());
        QVERIFY(QDir().mkpath(directory.filePath("plugin")));
        QVERIFY(QFile::copy(source, path));
        QVERIFY(QDir().mkpath(QFileInfo(path).dir().filePath("Help")));
        QVERIFY(QFile::copy(QFileInfo(source).dir().filePath("Help/Prefix.md"),
                            QFileInfo(path).dir().filePath("Help/Prefix.md")));
        Settings settings(directory.filePath("plugins.yaml"));
        QVERIFY(settings.load());
        QVERIFY(settings.setValue("enabled/sample.processors", true));
        QVERIFY(settings.sync());
        ProcessorTestHost host;
        PluginManager     manager(settings, directory.filePath("plugin"));
        manager.setHost(&host);
        auto& registry = manager.processors();
        registerNativeProcessors(registry, "native");
        QString error;
        QVERIFY2(manager.start(&error), qPrintable(error));
        const auto prefixType = registry.type("example.prefix");
        QVERIFY(prefixType);
        const auto content = prefixType->editor.value("documentation").toMap().value("content").toMap();
        QVERIFY(content.value("body").toString().contains("52 58 3A 20 41 00"));
        struct Observation
        {
            QList<Processor::Chunk> packets;
            QString                 error;
            int                     done = 0;
        };
        const auto callbacks = [](const std::shared_ptr<Observation>& result) {
            return Processor::Callbacks {[result](Processor::Chunk packet) {
                                             result->packets.append(std::move(packet));
                                         },
                                         [result](QString cause) {
                                             result->error = std::move(cause);
                                             ++result->done;
                                         }};
        };
        {
            auto runtime = registry.create("example.producer", {}, {}, &error);
            QVERIFY2(runtime, qPrintable(error));
            auto result = std::make_shared<Observation>();
            runtime->setOutputHandler([result](Processor::Chunk packet) { result->packets.append(std::move(packet)); });
            runtime->setErrorHandler([result](QString cause) { result->error = std::move(cause); });
            bool ready = false;
            runtime->activate([&](QString cause) {
                error = cause;
                ready = true;
            });
            QTRY_VERIFY(ready);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            QTRY_COMPARE(result->packets.size(), 1);
            QCOMPARE(result->packets.first().bytes, QByteArray("tick"));
            QCOMPARE(result->packets.first().port, 0);
            bool stopped = false;
            runtime->cancel([&] { stopped = true; });
            QTRY_VERIFY(stopped);
            QTest::qWait(30);
            QCOMPARE(result->packets.size(), 1);
            QVERIFY(result->error.isEmpty());
        }
        {
            auto runtime = registry.create("example.ack", {}, {}, &error);
            QVERIFY2(runtime, qPrintable(error));
            bool ready = false;
            runtime->activate([&](QString cause) {
                error = cause;
                ready = true;
            });
            QTRY_VERIFY(ready);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            auto tx = std::make_shared<Observation>();
            QCOMPARE(runtime->accept({QByteArray("hello"), 1}, callbacks(tx)), Processor::AcceptResult::Accepted);
            QTRY_COMPARE(tx->packets.size(), 1);
            QCOMPARE(tx->packets.first().bytes, QByteArray("REQ:hello"));
            QCOMPARE(tx->packets.first().port, 1);
            QCOMPARE(tx->done, 0);
            auto rx = std::make_shared<Observation>();
            QCOMPARE(runtime->accept({QByteArray("ordinary"), 0}, callbacks(rx)), Processor::AcceptResult::Accepted);
            QTRY_COMPARE(rx->done, 1);
            QCOMPARE(rx->packets.size(), 1);
            QCOMPARE(rx->packets.first().bytes, QByteArray("ordinary"));
            QCOMPARE(rx->packets.first().port, 0);
            auto ack = std::make_shared<Observation>();
            QCOMPARE(runtime->accept({QByteArray("ACK:hello"), 0}, callbacks(ack)), Processor::AcceptResult::Accepted);
            QTRY_COMPARE(ack->done, 1);
            QTRY_COMPARE(tx->done, 1);
            QVERIFY(ack->packets.isEmpty());
            QVERIFY2(tx->error.isEmpty(), qPrintable(tx->error));
            auto waiting = std::make_shared<Observation>();
            QCOMPARE(runtime->accept({QByteArray("stop"), 1}, callbacks(waiting)), Processor::AcceptResult::Accepted);
            QTRY_COMPARE(waiting->packets.size(), 1);
            QCOMPARE(waiting->done, 0);
            bool stopped = false;
            runtime->cancel([&] { stopped = true; });
            QTRY_VERIFY(stopped);
            QCOMPARE(waiting->done, 0);
            QCOMPARE(runtime->accept({QByteArray("late"), 0}, {}), Processor::AcceptResult::Rejected);
        }
        {
            auto runtime = registry.create("example.child", {}, {}, &error);
            QVERIFY2(runtime, qPrintable(error));
            bool ready = false;
            runtime->activate([&](QString cause) {
                error = cause;
                ready = true;
            });
            QTRY_VERIFY(ready);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            auto result = std::make_shared<Observation>();
            QCOMPARE(runtime->accept({QByteArray("\0\xab", 2), 0}, callbacks(result)),
                     Processor::AcceptResult::Accepted);
            QTRY_COMPARE(result->done, 1);
            QVERIFY2(result->error.isEmpty(), qPrintable(result->error));
            QCOMPARE(result->packets.size(), 1);
            QCOMPARE(result->packets.first().bytes, QByteArray("00AB"));
            QCOMPARE(result->packets.first().port, 0);
            bool stopped = false;
            runtime->cancel([&] { stopped = true; });
            QTRY_VERIFY(stopped);
        }
        QTRY_VERIFY(registry.canRemoveOwner("sample.processors"));
        QVERIFY2(manager.stop(&error), qPrintable(error));
        QVERIFY(!registry.type("example.producer"));
        QVERIFY(!registry.type("example.ack"));
        QVERIFY(!registry.type("example.child"));
        QVERIFY(QFile::remove(path));
    }

    void timerTasksRetireBeforePluginUnload()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto source = qEnvironmentVariable("LINEFLOW_PLUGIN_PATH", NODE_PLUGIN);
        const auto path   = directory.filePath("plugin/" + QFileInfo(source).fileName());
        QVERIFY(QDir().mkpath(directory.filePath("plugin")));
        QVERIFY(QFile::copy(source, path));
        QVERIFY(QDir().mkpath(QFileInfo(path).dir().filePath("Help")));
        QVERIFY(QFile::copy(QFileInfo(source).dir().filePath("Help/Prefix.md"),
                            QFileInfo(path).dir().filePath("Help/Prefix.md")));
        Settings settings(directory.filePath("plugins.yaml"));
        QVERIFY(settings.load());
        QVERIFY(settings.setValue("enabled/sample.processors", true));
        QVERIFY(settings.sync());
        ProcessorTestHost host;
        PluginManager     manager(settings, directory.filePath("plugin"));
        manager.setHost(&host);
        registerNativeProcessors(manager.processors(), "native");
        QString error;
        QVERIFY2(manager.start(&error), qPrintable(error));
        auto& registry = manager.processors();
        {
            QLibrary probe(path);
            auto     suspended = reinterpret_cast<int (*)()>(probe.resolve("heartbeatSuspensions"));
            QVERIFY2(suspended, qPrintable(probe.errorString()));
            for (int generation = 0; generation < 2; ++generation)
            {
                auto prepared = registry.prepare("example.heartbeat", {}, {}, &error);
                QVERIFY2(prepared, qPrintable(error));
                auto runtime = ThreadedProcessor::create(prepared, {}, &error);
                QVERIFY2(runtime, qPrintable(error));
                int outputs = 0;
                runtime->setOutputHandler([&](auto chunk) {
                    QCOMPARE(chunk.bytes, QByteArray("heartbeat"));
                    ++outputs;
                });
                QTRY_VERIFY(outputs > 0);
                QTRY_VERIFY(suspended() > 0);
                QVERIFY(!registry.canRemoveOwner("sample.processors"));
                bool stopped = false;
                runtime->cancel([&] { stopped = true; });
                QTRY_VERIFY(stopped);
                QCOMPARE(suspended(), 0);
                const int retiredOutputs = outputs;
                QTest::qWait(30);
                QCOMPARE(outputs, retiredOutputs);
                runtime.reset();
                prepared.reset();
                QTRY_VERIFY(registry.canRemoveOwner("sample.processors"));
            }
            probe.unload();
        }
        QVERIFY2(manager.stop(&error), qPrintable(error));
        QVERIFY(!registry.type("example.heartbeat"));
        QVERIFY2(manager.start(&error), qPrintable(error));
        QVERIFY(registry.type("example.heartbeat"));
        QVERIFY2(manager.stop(&error), qPrintable(error));
        QVERIFY(QFile::remove(path));
    }

    void startup_data()
    {
        QTest::addColumn<bool>("duplicate");
        QTest::newRow("duplicate") << true;
        QTest::newRow("prefix") << false;
    }

    void startup()
    {
        QFETCH(bool, duplicate);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto source = qEnvironmentVariable("LINEFLOW_PLUGIN_PATH", NODE_PLUGIN);
        const auto path   = directory.filePath("plugin/" + QFileInfo(source).fileName());
        QVERIFY(QDir().mkpath(directory.filePath("plugin")));
        QVERIFY(QFile::copy(source, path));
        QVERIFY(QDir().mkpath(QFileInfo(path).dir().filePath("Help")));
        QVERIFY(QFile::copy(QFileInfo(source).dir().filePath("Help/Prefix.md"),
                            QFileInfo(path).dir().filePath("Help/Prefix.md")));
        Settings settings(directory.filePath("plugins.yaml"));
        QVERIFY(settings.load());
        QVERIFY(settings.setValue("enabled/sample.processors", true));
        QVERIFY(settings.sync());
        ProcessorTestHost host;
        PluginManager     manager(settings, directory.filePath("plugin"));
        manager.setHost(&host);
        registerNativeProcessors(manager.processors(), "native");
        QString error;
        if (duplicate)
        {
            qputenv("LINEFLOW_TEST_DUPLICATE", "1");
        }
        const auto started = manager.start(&error);
        qunsetenv("LINEFLOW_TEST_DUPLICATE");
        QVERIFY2(manager.plugins().size() == 1, qPrintable(error));
        auto& registry = manager.processors();
        if (duplicate)
        {
            QVERIFY(manager.plugins().first().status != PluginManager::Status::Running);
            QVERIFY(!registry.type("example.prefix"));
            return;
        }
        QVERIFY2(started, qPrintable(error));
        QCOMPARE(manager.plugins().first().status, PluginManager::Status::Running);
        QLibrary probe(path);
        auto     count = reinterpret_cast<int (*)()>(probe.resolve("prefixConstructions"));
        QVERIFY2(count, qPrintable(probe.errorString()));
        {
            const auto type = registry.type("example.prefix");
            QVERIFY(type);
            QCOMPARE(type->title, "Add prefix");
            QCOMPARE(type->group, "Text");
            QCOMPARE(type->defaults.value("prefix").toString(), "RX: ");
            auto                   schema = std::make_shared<const SettingsSchema>(type->settingsSchema);
            SettingsFormModel      model(schema, settings.node(""));
            SettingsWidgetRegistry widgets;
            SettingsFormWidget     form(model, widgets);
            QVERIFY(form.visibleFields().contains("prefix"));
            QVERIFY(!registry.create(type->id,
                                     {
                                         {"prefix", QString(257, 'x')}
            },
                                     {},
                                     &error));
            QCOMPARE(count(), 0);
        }
        QVariantList nodes;
        for (const auto& value : QStringList {"A", "B"})
        {
            nodes.append(QVariantMap {
                {         "name",                           value},
                {         "lane",                            "rx"},
                {         "type",                "example.prefix"},
                {"configuration", QVariantMap {{"prefix", value}}}
            });
        }
        ProcessorRegistry::Definition definition {
            "sample.graph",
            "Graph",
            "lineflow",
            {{"channels", 1}, {"nodes", nodes}},
            {},
            {},
            {},
            {}
        };
        QVERIFY2(registry.publishDefinitions("workspace", {definition}, &error), qPrintable(error));
        QCOMPARE(count(), 0);
        auto runtime = registry.create("sample.graph", {}, {}, &error);
        QVERIFY2(runtime, qPrintable(error));
        QCOMPARE(count(), 2);
        QByteArray bytes;
        bool       done = false;
        runtime->accept({QByteArray("\0x", 2)},
                        {[&](auto chunk) { bytes += chunk.bytes; },
                         [&](QString reason) {
                             QVERIFY2(reason.isEmpty(), qPrintable(reason));
                             done = true;
                         }});
        QTRY_VERIFY(done);
        QCOMPARE(bytes, QByteArray("BA\0x", 4));
        QVERIFY(!registry.canRemoveOwner("sample.processors"));
        bool stopped = false;
        runtime->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
        runtime.reset();
        probe.unload();
        QVERIFY2(registry.publishDefinitions("workspace", {}, &error), qPrintable(error));
        QTRY_VERIFY(registry.canRemoveOwner("sample.processors"));
        QVERIFY2(manager.stop(&error), qPrintable(error));
        QVERIFY(!registry.type("example.prefix"));
        QVERIFY(QFile::remove(path));
    }
};

QTEST_MAIN(LineflowPluginTests)
#include "LineflowPluginTests.moc"
