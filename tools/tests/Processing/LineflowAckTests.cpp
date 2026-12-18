#include <QScopeGuard>
#include <QtTest>
#include <Termaster/Lineflow.h>
#include <chrono>
#include <optional>
namespace lf = termaster::lineflow;
using namespace std::chrono_literals;
namespace
{
class AckChannel final : public lf::Processor
{
public:
    static void describe(lf::NodeType<AckChannel>& node)
    {
        node.id("test.ack").name("ACK channel").group("Protocol");
        node.input("from_device", &AckChannel::receive)
            .title("Device")
            .flow(lf::Flow::Rx)
            .returns(&AckChannel::_terminal);
        node.input("from_terminal", &AckChannel::transmit).title("Terminal").flow(lf::Flow::Tx);
        node.output("to_terminal", &AckChannel::_terminal).title("Terminal").flow(lf::Flow::Rx);
        node.output("to_device", &AckChannel::_device).title("Device").flow(lf::Flow::Tx);
    }
    void start()
    {
        _ack.clear();
        _pending.reset();
    }

private:
    lf::Output             _terminal;
    lf::Output             _device;
    lf::Event              _ack;
    std::optional<quint64> _pending;
    quint64                _sequence = 0;
    lf::Task<void>         transmit(QByteArray data)
    {
        _ack.clear();
        _pending         = ++_sequence;
        const auto reset = qScopeGuard([this] { _pending.reset(); });
        co_await _device(QByteArray("REQ:") + QByteArray::number(*_pending) + ':' + data);
        co_await lf::waitFor(_ack.wait(), 2s);
    }
    std::optional<QByteArray> receive(QByteArray data)
    {
        if (!data.startsWith("ACK:"))
        {
            return data;
        }
        bool       valid = false;
        const auto id    = data.mid(4).toULongLong(&valid);
        if (valid && _pending && id == *_pending)
        {
            _ack.set();
        }
        return std::nullopt;
    }
};
struct Fixture
{
    std::shared_ptr<lf::ManualClock> clock = std::make_shared<lf::ManualClock>();
    std::unique_ptr<::Processor>     runtime;
    Fixture()
    {
        lf::Registry registry(clock);
        registry.add<AckChannel>();
        runtime = registry.types().first().create({}, {}, nullptr);
        if (runtime)
        {
            runtime->activate([](auto) { });
        }
    }
    ~Fixture()
    {
        if (runtime)
        {
            runtime->cancel([] { });
        }
    }
    void settle()
    {
        for (int i = 0; i < 10; ++i)
        {
            QCoreApplication::processEvents();
        }
    }
};
} // namespace
class LineflowAckTests final : public QObject
{
    Q_OBJECT
private slots:
    void earlyAckAndOrdinaryRx()
    {
        Fixture fixture;
        QVERIFY(fixture.runtime);
        fixture.settle();
        int               txDone = 0;
        int               rxDone = 0;
        QList<QByteArray> wire;
        const auto        receive = [&](QByteArray data) {
            QCOMPARE(fixture.runtime->accept({data, 0},
                                             {{},
                                              [&](auto error) {
                                                  QVERIFY2(error.isEmpty(), qPrintable(error));
                                                  ++rxDone;
                                              }}),
                     ::Processor::AcceptResult::Accepted);
        };
        QCOMPARE(fixture.runtime->accept({QByteArray("a\0b", 3), 1},
                                         {[&](auto chunk) {
                                              QCOMPARE(chunk.port, 1);
                                              wire.append(chunk.bytes);
                                              receive("ACK:1");
                                          },
                                          [&](auto error) {
                                              QVERIFY2(error.isEmpty(), qPrintable(error));
                                              ++txDone;
                                          }}),
                 ::Processor::AcceptResult::Accepted);
        QTRY_COMPARE(txDone, 1);
        QTRY_COMPARE(rxDone, 1);
        QCOMPARE(wire, QList<QByteArray> {QByteArray("REQ:1:a\0b", 9)});
        QList<QByteArray> ordinary;
        fixture.runtime->accept({QByteArray("ordinary"), 0},
                                {[&](auto chunk) {
                                     QCOMPARE(chunk.port, 0);
                                     ordinary.append(chunk.bytes);
                                 },
                                 [&](auto error) {
                                     QVERIFY(error.isEmpty());
                                     ++rxDone;
                                 }});
        QTRY_COMPARE(rxDone, 2);
        QCOMPARE(ordinary, QList<QByteArray> {QByteArray("ordinary")});
        receive("ACK:1");
        QTRY_COMPARE(rxDone, 3);
        QCOMPARE(txDone, 1);
        QCOMPARE(wire.size(), 1);
    }
    void missingLateAndUnrelatedAcksNeverRetry()
    {
        Fixture fixture;
        QVERIFY(fixture.runtime);
        fixture.settle();
        QList<QByteArray> wire;
        QList<QString>    completions;
        const auto        transmit = [&](QByteArray data) {
            QCOMPARE(fixture.runtime->accept({data, 1},
                                             {[&](auto chunk) { wire.append(chunk.bytes); },
                                              [&](auto error) { completions.append(error); }}),
                     ::Processor::AcceptResult::Accepted);
        };
        const auto ack = [&](const QByteArray& data) {
            bool done = false;
            fixture.runtime->accept({data, 0},
                                    {[&](auto) { QFAIL("ACK must be consumed"); },
                                     [&](auto error) {
                                         QVERIFY(error.isEmpty());
                                         done = true;
                                     }});
            fixture.settle();
            QVERIFY(done);
        };
        transmit("first");
        fixture.settle();
        ack("ACK:99");
        fixture.clock->advance(1999ms);
        fixture.settle();
        QVERIFY(completions.isEmpty());
        fixture.clock->advance(1ms);
        fixture.settle();
        QCOMPARE(completions.size(), 1);
        QVERIFY(!completions.first().isEmpty());
        QCOMPARE(wire.size(), 1);
        transmit("second");
        fixture.settle();
        ack("ACK:1");
        QVERIFY(completions.size() == 1);
        ack("ACK:2");
        fixture.settle();
        QCOMPARE(completions.size(), 2);
        QVERIFY(completions.last().isEmpty());
        ack("ACK:2");
        fixture.clock->advance(5s);
        fixture.settle();
        QCOMPARE(completions.size(), 2);
        QCOMPARE(wire, QList<QByteArray>({"REQ:1:first", "REQ:2:second"}));
    }
    void pressureDelaysReplyTimeoutAndCancellationSuppressesWake()
    {
        Fixture fixture;
        QVERIFY(fixture.runtime);
        fixture.settle();
        std::function<void()>  wake;
        int                    attempts    = 0;
        int                    completions = 0;
        ::Processor::Callbacks callbacks;
        QByteArray             attemptedPacket;
        callbacks.admit = [&](const auto& chunk, auto retry) {
            attemptedPacket = chunk.bytes;
            wake            = std::move(retry);
            ++attempts;
            return ::Processor::Admission::WouldBlock;
        };
        callbacks.completed = [&](auto) { ++completions; };
        fixture.runtime->accept({QByteArray("blocked"), 1}, std::move(callbacks));
        fixture.settle();
        QCOMPARE(attempts, 1);
        QCOMPARE(attemptedPacket, QByteArray("REQ:1:blocked"));
        QVERIFY(wake);
        fixture.clock->advance(10s);
        fixture.settle();
        QCOMPARE(completions, 0);
        QCOMPARE(attempts, 1);
        bool stopped = false;
        fixture.runtime->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
        wake();
        fixture.settle();
        QCOMPARE(attempts, 1);
        QCOMPARE(completions, 0);
    }
};
QTEST_GUILESS_MAIN(LineflowAckTests)
#include "LineflowAckTests.moc"
