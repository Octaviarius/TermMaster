#include <QSemaphore>
#include <QThread>
#include <QtTest>
#include <Termaster/Core/Processing/ProcessorRegistry.h>
#include <Termaster/Lineflow.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>
namespace lf = termaster::lineflow;
namespace
{
struct Probe
{
    QSemaphore        submitted;
    std::atomic<bool> entered       = false;
    std::atomic<bool> exited        = false;
    std::atomic<bool> stopped       = false;
    std::atomic<int>  attempts      = 0;
    lf::SendStatus    first         = lf::SendStatus::Closed;
    lf::SendStatus    second        = lf::SendStatus::Closed;
    lf::SendStatus    third         = lf::SendStatus::Closed;
    lf::SendStatus    afterClose    = lf::SendStatus::Accepted;
    bool              stopAfterExit = false;
    lf::Output*       output        = nullptr;
};
std::shared_ptr<Probe> nextProbe;
template <bool Fail = false>
class Producer final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Producer>& node)
    {
        node.id("test.producer").name("Producer");
        node.input("in", &Producer::process);
        node.output("out", &Producer::_out);
    }
    void start()
    {
        _probe->output = &_out;
        ctx().createThread([this](std::stop_token stop) {
            _probe->entered = true;
            if constexpr (Fail)
            {
                _probe->submitted.release();
                throw std::runtime_error("producer fixture failure");
            }
            char buffer[] = {'a', '\0', 'b'};
            ++_probe->attempts;
            _probe->first = _out(QByteArray::fromRawData(buffer, 3)).status();
            buffer[0]     = 'z';
            ++_probe->attempts;
            _probe->second = _out(QByteArray()).status();
            ++_probe->attempts;
            _probe->third = _out(QByteArray("refused")).status();
            _probe->submitted.release();
            while (!stop.stop_requested())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            _probe->exited = true;
        });
    }
    void stop()
    {
        _probe->stopAfterExit = _probe->exited;
        _probe->afterClose    = _out(QByteArray("closed")).status();
        _probe->stopped       = true;
    }

private:
    std::shared_ptr<Probe> _probe = nextProbe;
    lf::Output             _out;
    void                   process(QByteArray)
    {
    }
};
struct DuplexProbe
{
    std::mutex                  mutex;
    std::condition_variable_any condition;
    bool                        send = false;
    QSemaphore                  entered;
    std::atomic<bool>           exited = false;
    std::atomic<int>            status = int(lf::SendStatus::Closed);
};
std::shared_ptr<DuplexProbe> nextDuplex;
class DuplexProducer final : public lf::Processor
{
public:
    static void describe(lf::NodeType<DuplexProducer>& node)
    {
        node.id("test.duplex-producer").name("Duplex producer");
        node.input("rx", &DuplexProducer::process).flow(lf::Flow::Rx).returns(&DuplexProducer::_rx);
        node.input("tx", &DuplexProducer::process).flow(lf::Flow::Tx).returns(&DuplexProducer::_tx);
        node.output("rx_out", &DuplexProducer::_rx).flow(lf::Flow::Rx);
        node.output("tx_out", &DuplexProducer::_tx).flow(lf::Flow::Tx);
    }
    void start()
    {
        ctx().createThread([this](std::stop_token stop) {
            _probe->entered.release();
            std::unique_lock lock(_probe->mutex);
            if (_probe->condition.wait(lock, stop, [this] { return _probe->send; }))
            {
                lock.unlock();
                _probe->status = int(_tx(QByteArray("background-tx")).status());
                lock.lock();
                _probe->condition.wait(lock, stop, [] { return false; });
            }
            _probe->exited = true;
        });
    }

private:
    std::shared_ptr<DuplexProbe> _probe = nextDuplex;
    lf::Output                   _rx;
    lf::Output                   _tx;
    QByteArray                   process(QByteArray bytes)
    {
        return bytes;
    }
};
template <bool Fail = false>
std::unique_ptr<::Processor> create()
{
    lf::Registry registry;
    registry.add<Producer<Fail>>();
    ::Processor::Limits limits;
    limits.maxChunks = 2;
    limits.maxBytes  = 8;
    QString error;
    return registry.types().first().create({}, limits, &error);
}
} // namespace
class LineflowProducerTests final : public QObject
{
    Q_OBJECT
private slots:
    void flippedProducerPreservesIndependentAndSolicitedRoutes()
    {
        nextDuplex         = std::make_shared<DuplexProbe>();
        auto         probe = nextDuplex;
        lf::Registry declarations;
        declarations.add<DuplexProducer>();
        ProcessorRegistry registry;
        registry.registerType("fixture", declarations.types().first());
        ProcessorRegistry::Definition definition {
            "flipped-producer",
            "Flipped producer",
            "lineflow",
            {{"channels", 2},
              {"nodes",
              QVariantList {QVariantMap {{"name", "producer"},
                                         {"type", "test.duplex-producer"},
                                         {"lane", "duplex"},
                                         {"flipped", true}}}}},
            {},
            {},
            {},
            {}
        };
        QString error;
        QVERIFY2(registry.publishDefinitions("workspace", {definition}, &error), qPrintable(error));
        auto runtime = registry.create("flipped-producer", {}, {}, &error);
        QVERIFY2(runtime, qPrintable(error));
        QList<::Processor::Chunk> background;
        auto*                     owner = QThread::currentThread();
        runtime->setOutputHandler([&](auto chunk) {
            QCOMPARE(QThread::currentThread(), owner);
            background.append(chunk);
        });
        bool ready = false;
        runtime->activate([&](auto reason) {
            QVERIFY2(reason.isEmpty(), qPrintable(reason));
            ready = true;
        });
        QTRY_VERIFY(ready);
        QVERIFY(probe->entered.tryAcquire(1, 2000));
        QList<::Processor::Chunk> solicited;
        bool                      completed = false;
        QCOMPARE(runtime->accept({QByteArray("rx-transfer"), 0},
                                 {[&](auto chunk) { solicited.append(chunk); },
                                  [&](auto reason) {
                                      QVERIFY2(reason.isEmpty(), qPrintable(reason));
                                      completed = true;
                                  }}),
                 ::Processor::AcceptResult::Accepted);
        QTRY_VERIFY(completed);
        QCOMPARE(solicited.size(), 1);
        QCOMPARE(solicited.first().port, 0);
        QCOMPARE(solicited.first().bytes, QByteArray("rx-transfer"));
        {
            const std::lock_guard lock(probe->mutex);
            probe->send = true;
        }
        probe->condition.notify_all();
        QTRY_COMPARE(background.size(), 1);
        QCOMPARE(background.first().port, 0);
        QCOMPARE(background.first().bytes, QByteArray("background-tx"));
        QCOMPARE(probe->status.load(), int(lf::SendStatus::Accepted));
        bool stopped = false;
        runtime->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
        QVERIFY(probe->exited);
    }

    void boundedProducerCopiesPacketsAndStops()
    {
        nextProbe    = std::make_shared<Probe>();
        auto probe   = nextProbe;
        auto runtime = create();
        QVERIFY(runtime);
        QVERIFY(!probe->entered);
        QList<QByteArray> packets;
        auto*             owner = QThread::currentThread();
        runtime->setOutputHandler([&](auto chunk) {
            QCOMPARE(QThread::currentThread(), owner);
            packets.append(chunk.bytes);
        });
        bool ready = false;
        runtime->activate([&](auto error) {
            QVERIFY2(error.isEmpty(), qPrintable(error));
            ready = true;
        });
        QTRY_VERIFY(ready);
        QVERIFY(probe->submitted.tryAcquire(1, 2000));
        QCOMPARE(probe->first, lf::SendStatus::Accepted);
        QCOMPARE(probe->second, lf::SendStatus::Accepted);
        QCOMPARE(probe->third, lf::SendStatus::WouldBlock);
        QCOMPARE(probe->attempts.load(), 3);
        QTRY_COMPARE(packets.size(), 2);
        QCOMPARE(packets[0], QByteArray("a\0b", 3));
        QVERIFY(packets[1].isEmpty());
        QTest::qWait(10);
        QCOMPARE(packets.size(), 2);
        int cancelled = 0;
        runtime->cancel([&] { ++cancelled; });
        runtime->cancel([&] { ++cancelled; });
        QTRY_COMPARE(cancelled, 2);
        QVERIFY(probe->stopped);
        QVERIFY(probe->stopAfterExit);
        QCOMPARE(probe->afterClose, lf::SendStatus::Closed);
        QTest::qWait(10);
        QCOMPARE(packets.size(), 2);
    }
    void cancellationWithUndeliveredQueue()
    {
        nextProbe    = std::make_shared<Probe>();
        auto probe   = nextProbe;
        auto runtime = create();
        QVERIFY(runtime);
        int outputs = 0;
        runtime->setOutputHandler([&](auto) { ++outputs; });
        runtime->activate([](auto error) { QVERIFY(error.isEmpty()); });
        QVERIFY(probe->submitted.tryAcquire(1, 2000));
        QCOMPARE(probe->third, lf::SendStatus::WouldBlock);
        bool stopped = false;
        runtime->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
        QCOMPARE(outputs, 0);
        QVERIFY(probe->stopAfterExit);
    }
    void externalProducerDelivery()
    {
        nextProbe    = std::make_shared<Probe>();
        auto probe   = nextProbe;
        auto runtime = create();
        QVERIFY(runtime);
        int   outputs = 0;
        auto* owner   = QThread::currentThread();
        runtime->setOutputHandler([&](auto) {
            QCOMPARE(QThread::currentThread(), owner);
            ++outputs;
        });
        runtime->activate([](auto error) { QVERIFY(error.isEmpty()); });
        QVERIFY(probe->submitted.tryAcquire(1, 2000));
        QTRY_COMPARE(outputs, 2);
        lf::SendStatus status = lf::SendStatus::Closed;
        {
            std::jthread external([&] { status = (*probe->output)(QByteArray("x")).status(); });
        }
        QCOMPARE(status, lf::SendStatus::Accepted);
        QTRY_COMPARE(outputs, 3);
        bool stopped = false;
        runtime->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
    }
    void externalProducersShareCapacity()
    {
        nextProbe    = std::make_shared<Probe>();
        auto probe   = nextProbe;
        auto runtime = create();
        QVERIFY(runtime);
        int outputs = 0;
        runtime->setOutputHandler([&](auto) { ++outputs; });
        runtime->activate([](auto error) { QVERIFY(error.isEmpty()); });
        QVERIFY(probe->submitted.tryAcquire(1, 2000));
        QTRY_COMPARE(outputs, 2);
        std::atomic<int>          accepted = 0;
        std::atomic<int>          refused  = 0;
        std::atomic<int>          closed   = 0;
        QSemaphore                gate;
        std::vector<std::jthread> producers;
        for (int index = 0; index < 8; ++index)
        {
            producers.emplace_back([&] {
                gate.acquire();
                const auto status = (*probe->output)(QByteArray("x")).status();
                if (status == lf::SendStatus::Accepted)
                {
                    ++accepted;
                }
                else if (status == lf::SendStatus::WouldBlock)
                {
                    ++refused;
                }
                else
                {
                    ++closed;
                }
            });
        }
        gate.release(8);
        producers.clear();
        QCOMPARE(accepted.load(), 2);
        QCOMPARE(refused.load(), 6);
        QCOMPARE(closed.load(), 0);
        QTRY_COMPARE(outputs, 4);
        bool stopped = false;
        runtime->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
    }

    void workerFailureIsReportedOnOwner()
    {
        nextProbe    = std::make_shared<Probe>();
        auto runtime = create<true>();
        QVERIFY(runtime);
        QString reason;
        auto*   owner = QThread::currentThread();
        runtime->setErrorHandler([&](auto error) {
            QCOMPARE(QThread::currentThread(), owner);
            reason = error;
        });
        runtime->activate([](auto error) { QVERIFY(error.isEmpty()); });
        QTRY_VERIFY(!reason.isEmpty());
        QVERIFY(reason.contains("producer fixture failure"));
        bool stopped = false;
        runtime->cancel([&] { stopped = true; });
        QTRY_VERIFY(stopped);
    }
};
QTEST_GUILESS_MAIN(LineflowProducerTests)
#include "LineflowProducerTests.moc"
