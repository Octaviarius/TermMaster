#include <QTest>
#include <Termaster/Core/Processing/ThreadedProcessor.h>
#include <Termaster/Lineflow.h>
#include <stdexcept>

namespace lf = termaster::lineflow;
namespace
{
class Pair final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Pair>& node)
    {
        node.id("fixture.credit").name("Credit");
        node.input("in_rx", &Pair::send).flow(lf::Flow::Rx).returns(&Pair::_rx);
        node.input("in_tx", &Pair::send).flow(lf::Flow::Tx).returns(&Pair::_tx);
        node.output("rx", &Pair::_rx).flow(lf::Flow::Rx);
        node.output("tx", &Pair::_tx).flow(lf::Flow::Tx);
    }

private:
    lf::Output        _rx;
    lf::Output        _tx;
    QList<QByteArray> send(QByteArray data)
    {
        return {data + "1", data + "2"};
    }
};

class Sender final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Sender>& node)
    {
        node.id("fixture.sender").name("Sender");
        node.input("in", &Sender::send);
        node.output("out", &Sender::_output);
    }

private:
    lf::Output     _output;
    lf::Task<void> send(QByteArray data)
    {
        auto first = _output("first");
        if (first.status() != lf::SendStatus::Accepted)
        {
            throw std::runtime_error("No initial credit");
        }
        co_await first;
        if (data == "twice")
        {
            co_await first;
            co_return;
        }
        auto next = _output("second");
        if (next.status() != lf::SendStatus::WouldBlock)
        {
            throw std::runtime_error("Expected pressure");
        }
        if (data != "discard")
        {
            co_await next;
        }
    }
};

struct Sink
{
    bool                      blocked[2] {true, false};
    QList<::Processor::Chunk> packets;
    std::function<void()>     wake;
    ::Processor::Admission    admit(const ::Processor::Chunk& packet, std::function<void()> ready)
    {
        if (blocked[packet.port])
        {
            wake = std::move(ready);
            return ::Processor::Admission::WouldBlock;
        }
        packets.append(packet);
        return ::Processor::Admission::Accepted;
    }
    void release()
    {
        blocked[0]  = false;
        auto notify = std::exchange(wake, {});
        if (notify)
        {
            notify();
        }
        QCoreApplication::processEvents();
    }
};
} // namespace
class LineflowAdmissionTests final : public QObject
{
    Q_OBJECT
private slots:
    void awaitSend_data()
    {
        QTest::addColumn<QByteArray>("action");
        for (auto action : {"wait", "cancel", "discard", "twice"})
        {
            QTest::newRow(action) << QByteArray(action);
        }
    }

    void awaitSend()
    {
        QFETCH(QByteArray, action);
        lf::Registry nodes;
        nodes.add<Sender>();
        ::Processor::Limits limits;
        limits.maxChunks = 1;
        auto runtime     = nodes.types().first().create({}, limits, nullptr);
        QVERIFY(runtime);
        Sink                   sink;
        ::Processor::Callbacks callbacks;
        QStringList            results;
        callbacks.completed = [&](QString error) { results.append(error); };
        callbacks.admit     = [&](const auto& packet, auto wake) { return sink.admit(packet, std::move(wake)); };
        QCOMPARE(runtime->accept({action}, std::move(callbacks)), ::Processor::AcceptResult::Accepted);
        QVERIFY(results.isEmpty());
        QVERIFY(sink.wake);
        if (action == "cancel")
        {
            runtime->cancel({});
        }
        sink.release();
        if (action == "cancel")
        {
            QVERIFY(results.isEmpty());
            QVERIFY(sink.packets.isEmpty());
            return;
        }
        QTRY_COMPARE(results.size(), 1);
        QCOMPARE(results.first().isEmpty(), action != "twice");
        QCOMPARE(sink.packets.size(), action == "wait" ? 2 : 1);
        QCOMPARE(sink.packets.first().bytes, "first");
        if (action == "wait")
        {
            QCOMPARE(sink.packets.last().bytes, "second");
        }
    }

    void endToEnd_data()
    {
        QTest::addColumn<QString>("root");
        QTest::addColumn<bool>("threaded");
        QTest::newRow("direct") << QString("fixture.credit") << false;
        QTest::newRow("nested") << QString("outer") << false;
        QTest::newRow("worker") << QString("outer") << true;
    }

    void endToEnd()
    {
        QFETCH(QString, root);
        QFETCH(bool, threaded);
        lf::Registry nodes;
        nodes.add<Pair>();
        ProcessorRegistry registry;
        registry.registerType("test", nodes.types().first());
        auto graph = [](QString id, QString type) {
            QVariantMap stage {
                {         "name",        "stage"},
                {         "type",           type},
                {         "lane",       "duplex"},
                {      "flipped",           true},
                {"configuration", QVariantMap {}}
            };
            return ProcessorRegistry::Definition {
                id,
                id,
                "lineflow",
                {{"channels", 2}, {"nodes", QVariantList {stage}}},
                {},
                {},
                {},
                {}
            };
        };
        QString error;
        QVERIFY2(registry.publishDefinitions("graphs",
                                             {graph("inner", "fixture.credit"), graph("outer", "inner")},
                                             &error),
                 qPrintable(error));
        auto prepared = registry.prepare(root, {}, {}, &error);
        QVERIFY2(prepared, qPrintable(error));
        auto runtime = threaded ? ThreadedProcessor::create(prepared, {}, &error) : prepared->instantiate({}, &error);
        QVERIFY2(runtime, qPrintable(error));
        if (!threaded)
        {
            runtime->activate([](QString error) { QVERIFY(error.isEmpty()); });
        }
        Sink       sink;
        QList<int> completed;
        for (int port = 0; port < 2; ++port)
        {
            ::Processor::Callbacks callbacks;
            callbacks.admit     = [&](const auto& packet, auto wake) { return sink.admit(packet, std::move(wake)); };
            callbacks.completed = [&, port](QString reason) {
                QVERIFY2(reason.isEmpty(), qPrintable(reason));
                completed.append(port);
            };
            QCOMPARE(runtime->accept({port ? "tx" : "rx", port}, std::move(callbacks)),
                     ::Processor::AcceptResult::Accepted);
        }
        QTRY_COMPARE(completed.size(), 1);
        QCOMPARE(completed.first(), 1);
        QCOMPARE(sink.packets.size(), 2);
        QCOMPARE(sink.packets.first().bytes, "tx1");
        QVERIFY(sink.wake);
        sink.release();
        QTRY_COMPARE(completed.size(), 2);
        QCOMPARE(sink.packets.size(), 4);
        QCOMPARE(sink.packets[2].bytes, "rx1");
        QCOMPARE(sink.packets[3].bytes, "rx2");
        bool stopped = false;
        runtime->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
    }

    void immediateAcceptanceAndDeliveredPrefix()
    {
        Sink sink;
        sink.blocked[0] = false;
        lf::OutputQueue queue({}, [&](const auto& packet, auto wake) { return sink.admit(packet, wake); });
        int             delivered = 0;
        auto            result    = queue.send({QByteArray("prefix\0", 7), 0}, {}, [&](QString error) {
            QVERIFY(error.isEmpty());
            ++delivered;
        });
        QCOMPARE(result.status(), lf::SendStatus::Accepted);
        QCoreApplication::processEvents();
        QCOMPARE(sink.packets.size(), 1);
        QCOMPARE(sink.packets.first().bytes, QByteArray("prefix\0", 7));
        QCOMPARE(delivered, 1);
        int ready = 0;
        result.wait([&](lf::SendStatus status) {
            QCOMPARE(status, lf::SendStatus::Accepted);
            ++ready;
        });
        QCOMPARE(ready, 1);
        QCOMPARE(sink.packets.size(), 1);
        QVERIFY_THROWS_EXCEPTION(std::logic_error, result.wait([](auto) { }));
    }
    void discardedRefusalHasNoRetry()
    {
        Sink                sink;
        ::Processor::Limits limits;
        limits.maxChunks = 1;
        lf::OutputQueue queue(limits, [&](const auto& packet, auto wake) { return sink.admit(packet, wake); });
        QCOMPARE(queue.send({"head", 0}).status(), lf::SendStatus::Accepted);
        QVERIFY(bool(sink.wake));
        {
            auto result = queue.send({QByteArray("dropped"), 0});
            QCOMPARE(result.status(), lf::SendStatus::WouldBlock);
        }
        sink.release();
        QCOMPARE(sink.packets.size(), 1);
        QCOMPARE(sink.packets.first().bytes, QByteArray("head"));
        auto accepted = queue.send({QByteArray("next"), 0});
        QCOMPARE(accepted.status(), lf::SendStatus::Accepted);
        QCOMPARE(sink.packets.size(), 2);
    }
    void capacityReturnsBeforeAndAfterWaitRegistration_data()
    {
        QTest::addColumn<bool>("early");
        QTest::newRow("before") << true;
        QTest::newRow("after") << false;
    }
    void capacityReturnsBeforeAndAfterWaitRegistration()
    {
        QFETCH(bool, early);
        Sink                sink;
        ::Processor::Limits limits;
        limits.maxChunks = 1;
        lf::OutputQueue queue(limits, [&](const auto& packet, auto wake) { return sink.admit(packet, wake); });
        QCOMPARE(queue.send({"head", 0}).status(), lf::SendStatus::Accepted);
        QVERIFY(bool(sink.wake));
        auto result = queue.send({QByteArray("once"), 0});
        QCOMPARE(result.status(), lf::SendStatus::WouldBlock);
        if (early)
        {
            sink.release();
        }
        int ready = 0;
        result.wait([&](lf::SendStatus status) {
            QCOMPARE(status, lf::SendStatus::Accepted);
            ++ready;
        });
        if (!early)
        {
            sink.release();
        }
        QCoreApplication::processEvents();
        QCOMPARE(ready, 1);
        QCOMPARE(sink.packets.size(), 2);
        QCOMPARE(sink.packets.last().bytes, QByteArray("once"));
        if (sink.wake)
        {
            sink.wake();
        }
        QCoreApplication::processEvents();
        QCOMPARE(sink.packets.size(), 2);
        QCOMPARE(sink.packets.last().bytes, QByteArray("once"));
        QVERIFY_THROWS_EXCEPTION(std::logic_error, result.wait([](auto) { }));
    }
    void oppositePortContinuesAndWaitingPortKeepsFifo()
    {
        Sink            sink;
        lf::OutputQueue queue({}, [&](const auto& packet, auto wake) { return sink.admit(packet, wake); });
        auto            first  = queue.send({QByteArray("first"), 0});
        auto            second = queue.send({QByteArray("second"), 0});
        first.wait([](auto status) { QCOMPARE(status, lf::SendStatus::Accepted); });
        second.wait([](auto status) { QCOMPARE(status, lf::SendStatus::Accepted); });
        auto other = queue.send({QByteArray("other"), 1});
        QCOMPARE(other.status(), lf::SendStatus::Accepted);
        QCOMPARE(sink.packets.size(), 1);
        QCOMPARE(sink.packets.first().port, 1);
        sink.release();
        QCoreApplication::processEvents();
        QCOMPARE(sink.packets.size(), 3);
        QCOMPARE(sink.packets[1].bytes, QByteArray("first"));
        QCOMPARE(sink.packets[2].bytes, QByteArray("second"));
    }
    void retainedBudgetsAndZeroLengthFloodAreBounded()
    {
        Sink                sink;
        ::Processor::Limits limits;
        limits.maxBytes  = 2;
        limits.maxChunks = 2;
        lf::OutputQueue queue(limits, [&](const auto& packet, auto wake) { return sink.admit(packet, wake); });
        QCOMPARE(queue.send({"ab", 0}).status(), lf::SendStatus::Accepted);
        QCOMPARE(queue.send({{}, 0}).status(), lf::SendStatus::Accepted);
        {
            auto first  = queue.send({QByteArray("a"), 0});
            auto second = queue.send({QByteArray("b"), 0});
            QVERIFY_THROWS_EXCEPTION(std::length_error, queue.send({QByteArray("c"), 0}));
        }
        auto empty1 = queue.send({QByteArray("", 0), 0});
        auto empty2 = queue.send({QByteArray("", 0), 0});
        QVERIFY_THROWS_EXCEPTION(std::length_error, queue.send({QByteArray("", 0), 0}));
        queue.close();
    }
    void closureWakesWaiterAndSuppressesStaleDelivery()
    {
        Sink                sink;
        ::Processor::Limits limits;
        limits.maxChunks = 1;
        lf::OutputQueue queue(limits, [&](const auto& packet, auto wake) { return sink.admit(packet, wake); });
        QCOMPARE(queue.send({"head", 0}).status(), lf::SendStatus::Accepted);
        QVERIFY(bool(sink.wake));
        auto result = queue.send({QByteArray("pending"), 0});
        int  ready  = 0;
        result.wait([&](lf::SendStatus status) {
            QCOMPARE(status, lf::SendStatus::Closed);
            ++ready;
        });
        queue.close();
        QCoreApplication::processEvents();
        QCOMPARE(ready, 1);
        sink.release();
        QCOMPARE(ready, 1);
        QVERIFY(sink.packets.isEmpty());
        QCOMPARE(queue.send({QByteArray("late"), 0}).status(), lf::SendStatus::Closed);
    }
};
QTEST_GUILESS_MAIN(LineflowAdmissionTests)
#include "LineflowAdmissionTests.moc"
