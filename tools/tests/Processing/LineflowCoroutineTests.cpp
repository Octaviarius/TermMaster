#include <QTest>
#include <Termaster/Lineflow.h>
#include <chrono>
#include <stdexcept>

namespace lf = termaster::lineflow;
using namespace std::chrono_literals;
namespace
{
struct State
{
    int  entered       = 0;
    int  stopped       = 0;
    bool contextValid  = true;
    bool timeoutCaught = false;
};
class AsyncNode final : public lf::Processor
{
public:
    static inline State* state = nullptr;
    static void          describe(lf::NodeType<AsyncNode>& node)
    {
        node.id("async.fixture").name("Async fixture");
        node.input("rx", &AsyncNode::receive).flow(lf::Flow::Rx).returns(&AsyncNode::_rx);
        node.input("tx", &AsyncNode::transmit).flow(lf::Flow::Tx).returns(&AsyncNode::_tx);
        node.output("received", &AsyncNode::_rx).flow(lf::Flow::Rx);
        node.output("sent", &AsyncNode::_tx).flow(lf::Flow::Tx);
        node.property("slowStart", &AsyncNode::_slowStart).defaultValue(false);
    }
    lf::Task<void> start()
    {
        state->contextValid &= ctx().currentPacket() == nullptr;
        co_await lf::sleep(_slowStart ? 1s : 1ms);
        state->contextValid &= ctx().currentPacket() == nullptr;
    }
    lf::Task<void> stop()
    {
        state->contextValid &= ctx().cancelled() && ctx().currentPacket() == nullptr;
        co_await lf::sleep(1ms);
        ++state->stopped;
    }

private:
    lf::Output _rx;
    lf::Output _tx;
    lf::Event  _event;
    bool       _slowStart = false;

    lf::Task<QByteArray> receive(QByteArray data)
    {
        ++state->entered;
        const auto* packet = ctx().currentPacket();
        if (!packet)
        {
            throw std::logic_error("missing invocation context");
        }
        const auto request   = packet->request;
        state->contextValid &= packet->port == 0 && packet->data == data;
        _event.clear();
        if (data == "timeout")
        {
            try
            {
                co_await lf::waitFor(_event.wait(), 1ms);
            }
            catch (const lf::Timeout&)
            {
                state->timeoutCaught = true;
            }
        }
        else if (data == "throw")
        {
            co_await lf::sleep(1ms);
            throw std::runtime_error("after await");
        }
        else
        {
            co_await lf::waitFor(_event.wait(), 1s);
        }
        packet               = ctx().currentPacket();
        state->contextValid &= packet && packet->request == request && packet->port == 0 && packet->data == data;
        co_return data;
    }
    lf::Task<QByteArray> transmit(QByteArray data)
    {
        state->contextValid &= ctx().currentPacket() && ctx().currentPacket()->port == 1;
        co_await lf::sleep(1ms);
        state->contextValid &= ctx().currentPacket() && ctx().currentPacket()->port == 1;
        _event.set();
        co_return data;
    }
};
} // namespace
class LineflowCoroutineTests final : public QObject
{
    Q_OBJECT
private slots:
    void manualClockGatesReadiness()
    {
        auto  clock = std::make_shared<lf::ManualClock>();
        State state;
        AsyncNode::state = &state;
        lf::Registry registry(clock);
        registry.add<AsyncNode>();
        auto instance = registry.types().first().create(
            {
                {"slowStart", true}
        },
            {},
            nullptr);
        QVERIFY(instance);
        bool ready = false;
        instance->activate([&](QString result) { ready = result.isEmpty(); });
        clock->advance(999ms);
        QCoreApplication::processEvents();
        QVERIFY(!ready);
        clock->advance(1ms);
        QCoreApplication::processEvents();
        QVERIFY(ready);
        bool done = false;
        instance->cancel([&] { done = true; });
        clock->advance(1ms);
        QCoreApplication::processEvents();
        QVERIFY(done);
    }

    void oppositePortContinuesAndContextSurvives()
    {
        State state;
        AsyncNode::state = &state;
        lf::Registry registry;
        registry.add<AsyncNode>();
        QString error;
        auto    instance = registry.types().first().create({}, {}, &error);
        QVERIFY2(instance, qPrintable(error));
        bool ready = false;
        instance->activate([&](QString result) {
            error = result;
            ready = true;
        });
        QTRY_VERIFY(ready);
        QVERIFY(error.isEmpty());
        QList<int>             order;
        ::Processor::Callbacks rx;
        rx.completed = [&](QString result) {
            error = result;
            order.append(0);
        };
        QCOMPARE(instance->accept({QByteArray("saved\0bytes", 11), 0}, rx), ::Processor::AcceptResult::Accepted);
        QCOMPARE(state.entered, 1);
        QCOMPARE(instance->accept({QByteArray("second"), 0}, rx), ::Processor::AcceptResult::WouldBlock);
        ::Processor::Callbacks tx;
        tx.completed = [&](QString result) {
            error = result;
            order.append(1);
        };
        QCOMPARE(instance->accept({QByteArray("ack"), 1}, tx), ::Processor::AcceptResult::Accepted);
        QTRY_COMPARE(order.size(), 2);
        QCOMPARE(order, QList<int>({1, 0}));
        QVERIFY(error.isEmpty());
        QVERIFY(state.contextValid);
        bool stopped = false;
        instance->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
        QCOMPARE(state.stopped, 1);
    }
    void timeoutAndExceptionAfterSuspension()
    {
        State state;
        AsyncNode::state = &state;
        lf::Registry registry;
        registry.add<AsyncNode>();
        auto instance = registry.types().first().create({}, {}, nullptr);
        QVERIFY(instance);
        bool ready = false;
        instance->activate([&](QString) { ready = true; });
        QTRY_VERIFY(ready);
        for (const auto& data : {QByteArray("timeout"), QByteArray("throw")})
        {
            bool                   done = false;
            QString                error;
            ::Processor::Callbacks callbacks;
            callbacks.completed = [&](QString result) {
                error = result;
                done  = true;
            };
            QCOMPARE(instance->accept({data, 0}, callbacks), ::Processor::AcceptResult::Accepted);
            QTRY_VERIFY(done);
            QCOMPARE(error.isEmpty(), data == "timeout");
        }
        QVERIFY(state.timeoutCaught);
        QVERIFY(state.contextValid);
        bool stopped = false;
        instance->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
    }
    void cancellationDrainsStartAndHandler_data()
    {
        QTest::addColumn<bool>("duringStart");
        QTest::newRow("start") << true;
        QTest::newRow("handler") << false;
    }
    void cancellationDrainsStartAndHandler()
    {
        QFETCH(bool, duringStart);
        State state;
        AsyncNode::state = &state;
        lf::Registry registry;
        registry.add<AsyncNode>();
        auto instance = registry.types().first().create(
            {
                {"slowStart", duringStart}
        },
            {},
            nullptr);
        QVERIFY(instance);
        bool ready = false;
        instance->activate([&](QString) { ready = true; });
        int completions = 0;
        if (!duringStart)
        {
            QTRY_VERIFY(ready);
            ::Processor::Callbacks callbacks;
            callbacks.completed = [&](QString) { ++completions; };
            QCOMPARE(instance->accept({QByteArray("pending"), 0}, callbacks), ::Processor::AcceptResult::Accepted);
        }
        int        acknowledgements = 0;
        bool       drained          = true;
        const auto acknowledge      = [&] {
            drained &= state.stopped == 1;
            ++acknowledgements;
        };
        instance->cancel(acknowledge);
        instance->cancel(acknowledge);
        QCOMPARE(acknowledgements, 0);
        QTRY_COMPARE(acknowledgements, 2);
        QVERIFY(drained);
        QCOMPARE(state.stopped, 1);
        QCOMPARE(completions, 0);
        QVERIFY(state.contextValid);
    }
};
QTEST_GUILESS_MAIN(LineflowCoroutineTests)
#include "LineflowCoroutineTests.moc"
