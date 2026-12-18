#include <QTest>
#include <Termaster/Lineflow.h>
#include <chrono>
#include <stdexcept>

namespace lf = termaster::lineflow;
using namespace std::chrono_literals;
namespace
{
struct Seen
{
    int  ticks           = 0;
    int  active          = 0;
    int  maximumActive   = 0;
    int  tasks           = 0;
    int  stops           = 0;
    bool detachedContext = true;
};
class Background final : public lf::Processor
{
public:
    static inline Seen* seen = nullptr;
    static void         describe(lf::NodeType<Background>& node)
    {
        node.id("background").name("Background");
        node.input("incoming", &Background::process);
        node.output("outgoing", &Background::_output);
        node.property("timer", &Background::_timer).defaultValue(false);
    }
    void start()
    {
        if (_timer)
        {
            ctx().timer(10ms, [this] { return tick(); }, true);
        }
    }
    void stop()
    {
        ++seen->stops;
    }

private:
    lf::Output _output;
    bool       _timer = false;
    void       process(QByteArray data)
    {
        if (!ctx().currentPacket())
        {
            throw std::logic_error("missing handler context");
        }
        ctx().createTask(work(data));
    }
    lf::Task<void> tick()
    {
        seen->detachedContext &= ctx().currentPacket() == nullptr;
        ++seen->ticks;
        ++seen->active;
        seen->maximumActive = qMax(seen->maximumActive, seen->active);
        co_await lf::sleep(5ms);
        seen->detachedContext &= ctx().currentPacket() == nullptr;
        --seen->active;
        _output(QByteArray("tick"));
    }
    lf::Task<void> work(QByteArray data)
    {
        ++seen->tasks;
        seen->detachedContext &= ctx().currentPacket() == nullptr;
        co_await lf::sleep(5ms);
        seen->detachedContext &= ctx().currentPacket() == nullptr;
        if (data == "error")
        {
            throw std::runtime_error("detached fixture error");
        }
        _output(data);
    }
};
void advanceClock(const std::shared_ptr<lf::ManualClock>& clock, std::chrono::milliseconds delay)
{
    clock->advance(delay);
    QCoreApplication::processEvents();
}
} // namespace
class LineflowBackgroundTests final : public QObject
{
    Q_OBJECT
private slots:
    void repeatedTimersAwaitCallbacksAndCancelStaleDelivery()
    {
        Seen seen;
        Background::seen   = &seen;
        auto         clock = std::make_shared<lf::ManualClock>();
        lf::Registry registry(clock);
        registry.add<Background>();
        auto instance = registry.types().first().create(
            {
                {"timer", true}
        },
            {},
            nullptr);
        QVERIFY(instance);
        QList<QByteArray> packets;
        instance->setOutputHandler([&](::Processor::Chunk chunk) { packets.append(chunk.bytes); });
        bool ready = false;
        instance->activate([&](QString error) { ready = error.isEmpty(); });
        QVERIFY(ready);
        advanceClock(clock, 5ms);
        QCOMPARE(seen.ticks, 0);
        advanceClock(clock, 5ms);
        QCOMPARE(seen.ticks, 1);
        QVERIFY(packets.isEmpty());
        advanceClock(clock, 5ms);
        QCOMPARE(packets, QList<QByteArray> {QByteArray("tick")});
        advanceClock(clock, 5ms);
        QCOMPARE(seen.ticks, 1);
        advanceClock(clock, 5ms);
        QCOMPARE(seen.ticks, 2);
        QCOMPARE(seen.maximumActive, 1);
        int cancelled = 0;
        instance->cancel([&] { ++cancelled; });
        instance->cancel([&] { ++cancelled; });
        QCoreApplication::processEvents();
        QCOMPARE(cancelled, 2);
        QCOMPARE(seen.stops, 1);
        advanceClock(clock, 100ms);
        QCOMPARE(packets.size(), 1);
        QCOMPARE(seen.ticks, 2);
        QVERIFY(seen.detachedContext);
    }
    void detachedWorkHasNoPacketAndReportsFailure()
    {
        Seen seen;
        Background::seen   = &seen;
        auto         clock = std::make_shared<lf::ManualClock>();
        lf::Registry registry(clock);
        registry.add<Background>();
        auto instance = registry.types().first().create({}, {}, nullptr);
        QVERIFY(instance);
        instance->activate([](QString) { });
        QList<QByteArray> packets;
        instance->setOutputHandler([&](::Processor::Chunk chunk) { packets.append(chunk.bytes); });
        ::Processor::Callbacks callbacks;
        callbacks.completed = [](QString) { };
        QCOMPARE(instance->accept({QByteArray("ok"), 0}, callbacks), ::Processor::AcceptResult::Accepted);
        advanceClock(clock, 5ms);
        QCOMPARE(packets, QList<QByteArray> {QByteArray("ok")});
        QCOMPARE(instance->accept({QByteArray("error"), 0}, callbacks), ::Processor::AcceptResult::Accepted);
        advanceClock(clock, 5ms);
        QVERIFY(instance->diagnostics().contains("detached fixture error"));
        QCOMPARE(packets.size(), 1);
        QVERIFY(seen.detachedContext);
        instance->cancel({});
    }
    void taskBudgetIsBounded()
    {
        Seen seen;
        Background::seen   = &seen;
        auto         clock = std::make_shared<lf::ManualClock>();
        lf::Registry registry(clock);
        registry.add<Background>();
        ::Processor::Limits limits;
        limits.maxChunks = 1;
        auto instance    = registry.types().first().create({}, limits, nullptr);
        QVERIFY(instance);
        instance->activate([](QString) { });
        QStringList            results;
        ::Processor::Callbacks callbacks;
        callbacks.completed = [&](QString error) { results.append(error); };
        QCOMPARE(instance->accept({QByteArray("one"), 0}, callbacks), ::Processor::AcceptResult::Accepted);
        QCOMPARE(instance->accept({QByteArray("two"), 0}, callbacks), ::Processor::AcceptResult::Accepted);
        QCOMPARE(seen.tasks, 1);
        QVERIFY(!results.last().isEmpty() || !instance->diagnostics().isEmpty());
        instance->cancel({});
        advanceClock(clock, 100ms);
        QCOMPARE(seen.tasks, 1);
        QCOMPARE(seen.stops, 1);
    }
};
QTEST_GUILESS_MAIN(LineflowBackgroundTests)
#include "LineflowBackgroundTests.moc"
