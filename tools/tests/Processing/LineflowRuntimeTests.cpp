#include <QtTest>
#include <Termaster/Lineflow.h>
#include <optional>
#include <stdexcept>
namespace lf = termaster::lineflow;
namespace
{
int constructions = 0;
class Runtime final : public lf::Processor
{
public:
    Runtime()
    {
        ++constructions;
    }
    static void describe(lf::NodeType<Runtime>& node)
    {
        node.id("test.runtime").name("Runtime");
        node.input("in", &Runtime::process).returns(&Runtime::out);
        node.output("out", &Runtime::out);
        node.property("mode", &Runtime::mode)
            .defaultValue("echo")
            .choices({"echo", "drop", "many", "throw", "mix", "explicit"});
    }

private:
    QString           mode;
    lf::Output        out;
    QList<QByteArray> process(QByteArray data)
    {
        if (mode == "drop")
        {
            return {};
        }
        if (mode == "many")
        {
            return {data, QByteArray(), data};
        }
        if (mode == "throw" || mode == "mix" || mode == "explicit")
        {
            if (out(data).status() != lf::SendStatus::Accepted)
            {
                throw std::runtime_error("send refused");
            }
            if (mode == "throw")
            {
                throw std::runtime_error("fixture failure");
            }
            if (mode == "explicit")
            {
                return {};
            }
        }
        return {data};
    }
};
class Cross final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Cross>& node)
    {
        node.id("test.cross").name("Cross");
        node.input("rx", &Cross::process).flow(lf::Flow::Rx).returns(&Cross::tx);
        node.input("tx", &Cross::process).flow(lf::Flow::Tx).returns(&Cross::rx);
        node.output("rx_out", &Cross::rx).flow(lf::Flow::Rx);
        node.output("tx_out", &Cross::tx).flow(lf::Flow::Tx);
    }

private:
    lf::Output rx;
    lf::Output tx;
    QByteArray process(QByteArray data)
    {
        return data;
    }
};
std::unique_ptr<::Processor> create(const QString& mode, ::Processor::Limits limits = {})
{
    lf::Registry registry;
    registry.add<Runtime>();
    QString error;
    return registry.types().first().create(
        {
            {"mode", mode}
    },
        limits,
        &error);
}
} // namespace
class LineflowRuntimeTests final : public QObject
{
    Q_OBJECT
private slots:
    void crossDirectionReturns()
    {
        lf::Registry registry;
        registry.add<Cross>();
        QString error;
        auto    instance = registry.types().first().create({}, {}, &error);
        QVERIFY2(instance, qPrintable(error));
        for (int input = 0; input < 2; ++input)
        {
            int outputPort  = -1;
            int completions = 0;
            instance->accept({QByteArray("packet"), input},
                             {[&](auto chunk) {
                                  outputPort = chunk.port;
                                  QCOMPARE(chunk.bytes, QByteArray("packet"));
                              },
                              [&](auto message) {
                                  QVERIFY2(message.isEmpty(), qPrintable(message));
                                  ++completions;
                              }});
            QTRY_COMPARE(completions, 1);
            QCOMPARE(outputPort, 1 - input);
        }
    }
    void validatesBeforeConstruction()
    {
        const auto before = constructions;
        QVERIFY(!create("invalid"));
        QCOMPARE(constructions, before);
        auto first  = create("echo");
        auto second = create("drop");
        QVERIFY(first && second);
        QCOMPARE(constructions, before + 2);
        QCOMPARE(first->configuration().value("mode").toString(), QString("echo"));
        QCOMPARE(second->configuration().value("mode").toString(), QString("drop"));
    }
    void packets_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QByteArray>("input");
        QTest::addColumn<QList<QByteArray>>("expected");
        const QByteArray binary("a\0b", 3);
        QTest::newRow("nul") << QString("echo") << binary << QList<QByteArray> {binary};
        QTest::newRow("empty") << QString("echo") << QByteArray() << QList<QByteArray> {QByteArray()};
        QTest::newRow("drop") << QString("drop") << binary << QList<QByteArray> {};
        QTest::newRow("many") << QString("many") << binary << QList<QByteArray> {binary, QByteArray(), binary};
        QTest::newRow("explicit") << QString("explicit") << binary << QList<QByteArray> {binary};
    }
    void packets()
    {
        QFETCH(QString, mode);
        QFETCH(QByteArray, input);
        QFETCH(QList<QByteArray>, expected);
        auto instance = create(mode);
        QVERIFY(instance);
        QList<QByteArray> output;
        int               completions = 0;
        QString           error;
        QCOMPARE(instance->accept({input},
                                  {[&](auto chunk) {
                                       QCOMPARE(completions, 0);
                                       output.append(chunk.bytes);
                                   },
                                   [&](auto message) {
                                       error = message;
                                       ++completions;
                                   }}),
                 ::Processor::AcceptResult::Accepted);
        QTRY_COMPARE(completions, 1);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(output, expected);
    }
    void explicitPrefixSurvivesFailure_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("throw") << QString("throw");
        QTest::newRow("mixed") << QString("mix");
    }
    void explicitPrefixSurvivesFailure()
    {
        QFETCH(QString, mode);
        auto instance = create(mode);
        QVERIFY(instance);
        QList<QByteArray> output;
        QString           error;
        int               completions = 0;
        instance->accept({QByteArray("prefix")},
                         {[&](auto chunk) {
                              QCOMPARE(completions, 0);
                              output.append(chunk.bytes);
                          },
                          [&](auto message) {
                              error = message;
                              ++completions;
                          }});
        QTRY_COMPARE(completions, 1);
        QVERIFY(!error.isEmpty());
        QCOMPARE(output, QList<QByteArray> {QByteArray("prefix")});
    }
    void returnedBatchIsAtomic()
    {
        ::Processor::Limits limits;
        limits.maxBytes = 3;
        auto instance   = create("many", limits);
        QVERIFY(instance);
        int     outputs   = 0;
        bool    completed = false;
        QString error;
        instance->accept({QByteArray("ab")},
                         {[&](auto) { ++outputs; },
                          [&](auto message) {
                              error     = message;
                              completed = true;
                          }});
        QTRY_VERIFY(completed);
        QVERIFY(!error.isEmpty());
        QCOMPARE(outputs, 0);
    }
    void samePortReentryAndCancellation()
    {
        auto instance = create("explicit");
        QVERIFY(instance);
        int  callbacks = 0;
        bool cancelled = false;
        instance->accept({QByteArray("one")},
                         {[&](auto) {
                              QCOMPARE(instance->accept({QByteArray("nested")},
                                                        {[&](auto) { ++callbacks; }, [&](auto) { ++callbacks; }}),
                                       ::Processor::AcceptResult::WouldBlock);
                              instance->cancel([&] { cancelled = true; });
                          },
                          [&](auto) { ++callbacks; }});
        QTRY_VERIFY(cancelled);
        QCOMPARE(callbacks, 0);
        QCOMPARE(instance->accept({QByteArray("after")}, {}), ::Processor::AcceptResult::Rejected);
    }
};
QTEST_GUILESS_MAIN(LineflowRuntimeTests)
#include "LineflowRuntimeTests.moc"
