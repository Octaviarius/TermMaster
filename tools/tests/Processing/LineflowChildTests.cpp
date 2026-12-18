#include <QJsonArray>
#include <QTest>
#include <Termaster/Core/Help/NodeReference.h>
#include <Termaster/Core/Processing/NativeProcessors.h>
#include <Termaster/Core/Processing/ProcessorRegistry.h>
#include <Termaster/Lineflow.h>

namespace lf = termaster::lineflow;
namespace
{
class Children final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Children>& node)
    {
        node.id("test.children").name("Declared children");
        node.input("incoming", &Children::process).returns(&Children::_output);
        node.output("outgoing", &Children::_output);
        node.child("frames", &Children::_frames, "native.framer")
            .configuration({
                {       "ending", "\\n"},
                {"includeEnding", false}
        });
        node.child("first", &Children::_first, "native.hex-encoder")
            .configuration({
                { "separator",      ""},
                {"letterCase", "upper"}
        });
        node.child("second", &Children::_second, "native.hex-encoder")
            .configuration({
                { "separator",      ""},
                {"letterCase", "upper"}
        });
    }

private:
    lf::Output                  _output;
    lf::Node                    _frames;
    lf::Node                    _first;
    lf::Node                    _second;
    lf::Task<QList<QByteArray>> process(QByteArray data)
    {
        QList<QByteArray> result;
        const auto        frames = co_await _frames.process(std::move(data));
        for (const auto& frame : frames)
        {
            result.append(co_await _first.process(frame));
            const auto packets = co_await _second.processWithPorts(frame);
            for (const auto& packet : packets)
            {
                if (packet.port != 0)
                {
                    throw std::logic_error("unexpected child port");
                }
                result.append(packet.bytes);
            }
        }
        co_return result;
    }
};
class Outer final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Outer>& node)
    {
        node.id("test.outer").name("Nested children");
        node.input("incoming", &Outer::process).returns(&Outer::_output);
        node.output("outgoing", &Outer::_output);
        node.child("pipeline", &Outer::_pipeline, "test.children")
            .configuration({
                {"children", QVariantMap {{"first", QVariantMap {{"letterCase", "lower"}}}}}
        });
    }

private:
    lf::Output                  _output;
    lf::Node                    _pipeline;
    lf::Task<QList<QByteArray>> process(QByteArray data)
    {
        co_return co_await _pipeline.process(std::move(data));
    }
};
void registerChildren(ProcessorRegistry& registry)
{
    registerNativeProcessors(registry, "native");
    lf::Registry sdk;
    sdk.add<Children>();
    for (auto type : sdk.types())
    {
        registry.registerType("sdk.children", std::move(type));
    }
}
} // namespace
class LineflowChildTests final : public QObject
{
    Q_OBJECT
private slots:
    void declaredAliasesMatchPythonPacketsAndSettings()
    {
        ProcessorRegistry registry;
        registerChildren(registry);
        const QVariantMap overrides {
            {"children",
             QVariantMap {{"first", QVariantMap {{"letterCase", "lower"}}},
                          {"second", QVariantMap {{"separator", ":"}}}}}
        };
        QString    error;
        const auto properties = registry.properties("test.children", {}, overrides, &error);
        QVERIFY2(properties, qPrintable(error));
        QStringList paths;
        for (const auto& property : *properties)
        {
            paths.append(property.path);
        }
        QVERIFY(paths.contains("children/first"));
        QVERIFY(paths.contains("children/second"));
        QVERIFY(paths.contains("children/frames"));
        const auto  reference = NodeReference::describe(registry, *registry.type("test.children"));
        QStringList groups;
        for (const auto& entry : reference.value("fields").toArray())
        {
            groups.append(entry.toObject().value("group").toString().section('/', 0, 1).trimmed());
        }
        QVERIFY(groups.contains("children/first"));
        QVERIFY(groups.contains("children/second"));
        const auto prepared = registry.prepare("test.children", {}, {}, &error);
        QVERIFY2(prepared, qPrintable(error));
        auto instance = prepared->instantiate(overrides, &error);
        QVERIFY2(instance, qPrintable(error));
        bool ready = false;
        instance->activate([&](QString result) {
            error = result;
            ready = true;
        });
        QTRY_VERIFY(ready);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QList<QByteArray> outputs;
        auto              invoke = [&](QByteArray data) {
            auto                   done = std::make_shared<bool>(false);
            ::Processor::Callbacks callbacks;
            callbacks.output    = [&](::Processor::Chunk packet) { outputs.append(packet.bytes); };
            callbacks.completed = [&, done](QString result) {
                error = result;
                *done = true;
            };
            const auto accepted = instance->accept({std::move(data), 0}, std::move(callbacks));
            if (accepted != ::Processor::AcceptResult::Accepted)
            {
                error = "input not accepted";
            }
            return done;
        };
        auto done = invoke(QByteArray("\xab", 1));
        QTRY_VERIFY(*done);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(outputs.isEmpty());
        done = invoke(QByteArray("\xcd\n\xef\n", 4));
        QTRY_VERIFY(*done);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(outputs, (QList<QByteArray> {"abcd", "AB:CD", "ef", "EF"}));
        bool stopped = false;
        instance->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
    }
    void nestedDefaultsOverridesAndRetirement()
    {
        ProcessorRegistry registry;
        registerChildren(registry);
        lf::Registry sdk;
        sdk.add<Outer>();
        registry.registerType("sdk.outer", sdk.types().first());
        const QVariantMap overrides {
            {"children",
             QVariantMap {{"pipeline",
                           QVariantMap {{"children",
                                         QVariantMap {{"first", QVariantMap {{"letterCase", "upper"}}},
                                                      {"second", QVariantMap {{"separator", ":"}}}}}}}}}
        };
        QString    error;
        const auto properties = registry.properties("test.outer", {}, overrides, &error);
        QVERIFY2(properties, qPrintable(error));
        QStringList paths;
        for (const auto& property : *properties)
        {
            paths.append(property.path);
        }
        QVERIFY(paths.contains(""));
        QVERIFY(paths.contains("children/pipeline"));
        QVERIFY(paths.contains("children/pipeline/children/first"));
        QVERIFY(paths.contains("children/pipeline/children/second"));
        ProcessorRegistry::Definition graph {
            "nested.graph",
            "Nested graph",
            "lineflow",
            {{"channels", 1},
              {"nodes",
              QVariantList {QVariantMap {{"name", "Parent"}, {"type", "test.outer"}, {"configuration", overrides}}}}},
            {},
            {},
            {},
            {}
        };
        QVERIFY2(registry.publishDefinitions("workspace", {graph}, &error), qPrintable(error));
        const auto graphProperties = registry.properties("nested.graph", {}, {}, &error);
        QVERIFY2(graphProperties, qPrintable(error));
        paths.clear();
        for (const auto& property : *graphProperties)
        {
            paths.append(property.path);
        }
        QVERIFY(paths.contains("Parent/children/pipeline/children/first"));

        auto prepared = registry.prepare("test.outer", {}, {}, &error);
        QVERIFY2(prepared, qPrintable(error));
        auto first = prepared->instantiate({}, &error);
        QVERIFY2(first, qPrintable(error));
        auto second = prepared->instantiate(overrides, &error);
        QVERIFY2(second, qPrintable(error));
        int ready = 0;
        for (const auto& instance : {first, second})
        {
            instance->activate([&](auto cause) {
                QVERIFY2(cause.isEmpty(), qPrintable(cause));
                ++ready;
            });
        }
        QTRY_COMPARE(ready, 2);
        const auto invoke =
            [&](const std::shared_ptr<::Processor>& instance, QByteArray data, QList<QByteArray>& output) {
                auto       done     = std::make_shared<bool>(false);
                const auto accepted = instance->accept({std::move(data), 0},
                                                       {[&output](auto packet) { output.append(packet.bytes); },
                                                        [done, &error](auto cause) {
                                                            error = cause;
                                                            *done = true;
                                                        }});
                if (accepted != ::Processor::AcceptResult::Accepted)
                {
                    error = "input not accepted";
                }
                return done;
            };
        QList<QByteArray> firstOutput;
        QList<QByteArray> secondOutput;
        auto              done = invoke(first, QByteArray("\xab", 1), firstOutput);
        QTRY_VERIFY(*done);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(firstOutput.isEmpty());
        done = invoke(second, QByteArray("\xcd\xef\n", 3), secondOutput);
        QTRY_VERIFY(*done);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(secondOutput, (QList<QByteArray> {"CDEF", "CD:EF"}));
        done = invoke(first, QByteArray("\xcd\n", 2), firstOutput);
        QTRY_VERIFY(*done);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(firstOutput, (QList<QByteArray> {"abcd", "ABCD"}));
        QVERIFY(!registry.canRemoveOwner("sdk.outer"));
        QVERIFY(!registry.canRemoveOwner("sdk.children"));
        QVERIFY(!registry.canRemoveOwner("native"));
        int stopped = 0;
        first->cancel([&] { ++stopped; });
        second->cancel([&] { ++stopped; });
        QTRY_COMPARE(stopped, 2);
        first.reset();
        second.reset();
        prepared.reset();
        QTRY_VERIFY(registry.canRemoveOwner("sdk.outer"));
        QTRY_VERIFY(registry.canRemoveOwner("sdk.children"));
        QVERIFY2(registry.removeOwner("sdk.outer", &error), qPrintable(error));
    }

    void nestedChildOverridesRejectUnknownAliasesAndInvalidFields()
    {
        ProcessorRegistry registry;
        registerChildren(registry);
        lf::Registry sdk;
        sdk.add<Outer>();
        registry.registerType("sdk.outer", sdk.types().first());
        QString error;
        auto    prepared = registry.prepare("test.outer", {}, {}, &error);
        QVERIFY2(prepared, qPrintable(error));
        const QList<QVariantMap>
            invalid {{{"children", QVariantMap {{"unknown", QVariantMap {}}}}},
                     {{"children",
                       QVariantMap {
                           {"pipeline", QVariantMap {{"children", QVariantMap {{"unknown", QVariantMap {}}}}}}}}},
                     {{"children",
                       QVariantMap {
                           {"pipeline",
                            QVariantMap {
                                {"children", QVariantMap {{"first", QVariantMap {{"letterCase", "invalid"}}}}}}}}}},
                     {{"children",
                       QVariantMap {{"pipeline", QVariantMap {{"children", QVariantMap {{"first", 42}}}}}}}}};
        for (const auto& values : invalid)
        {
            QVERIFY(!registry.resolveConfiguration("test.outer", {}, values, &error));
            QVERIFY(!error.isEmpty());
            QVERIFY(!registry.properties("test.outer", {}, values, &error));
            QVERIFY(!error.isEmpty());
            QVERIFY(!prepared->instantiate(values, &error));
            QVERIFY(!error.isEmpty());
        }
    }

    void childCountAndDepthLimitsRejectPreparation()
    {
        ProcessorRegistry registry;
        registerChildren(registry);
        ::Processor::Limits limits;
        limits.maxInstances = 1;
        QString error;
        QVERIFY(!registry.prepare("test.children", {}, limits, &error));
        QVERIFY(!error.isEmpty());
        limits.maxInstances = 256;
        limits.maxDepth     = 1;
        error.clear();
        QVERIFY(!registry.prepare("test.children", {}, limits, &error));
        QVERIFY(!error.isEmpty());
    }
};
QTEST_GUILESS_MAIN(LineflowChildTests)
#include "LineflowChildTests.moc"
