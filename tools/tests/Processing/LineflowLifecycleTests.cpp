#include <QTest>
#include <QThread>
#include <QTimer>
#include <Termaster/Core/Processing/ThreadedProcessor.h>
#include <Termaster/Lineflow.h>
#include <atomic>
#include <stdexcept>

namespace lf = termaster::lineflow;
namespace
{
struct Seen
{
    std::atomic<int>      starts {0};
    std::atomic<int>      stops {0};
    std::atomic<QThread*> startThread {nullptr};
    std::atomic<QThread*> packetThread {nullptr};
    std::atomic<QThread*> stopThread {nullptr};
};
class Lifecycle final : public lf::Processor
{
public:
    static inline Seen* observation = nullptr;
    static void         describe(lf::NodeType<Lifecycle>& node)
    {
        node.id("lifecycle").name("Lifecycle");
        node.input("input", &Lifecycle::process).returns(&Lifecycle::_output);
        node.output("output", &Lifecycle::_output);
        node.property("prefix", &Lifecycle::_prefix).defaultValue("ready:");
        node.property("fail", &Lifecycle::_fail).defaultValue(false);
    }
    void start()
    {
        ++observation->starts;
        observation->startThread = QThread::currentThread();
        if (_fail)
        {
            throw std::runtime_error("startup failed");
        }
        _output(_prefix.toUtf8());
    }
    void stop()
    {
        if (!ctx().cancelled())
        {
            throw std::logic_error("stop without cancellation");
        }
        ++observation->stops;
        observation->stopThread = QThread::currentThread();
    }

private:
    QString    _prefix;
    bool       _fail = false;
    lf::Output _output;
    QByteArray process(QByteArray data)
    {
        observation->packetThread = QThread::currentThread();
        return _prefix.toUtf8() + data;
    }
};

class Delayed final : public ::Processor
{
public:
    explicit Delayed(std::shared_ptr<Seen> seen) : _seen(std::move(seen))
    {
    }
    QVariantMap configuration() const override
    {
        return {};
    }
    void activate(std::function<void(QString)> ready) override
    {
        ++_seen->starts;
        _seen->startThread = QThread::currentThread();
        QTimer::singleShot(20, this, [this, ready = std::move(ready)] {
            if (!_stopped)
            {
                _ready = true;
                ready({});
            }
        });
    }
    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        if (_stopped)
        {
            return AcceptResult::Rejected;
        }
        if (!_ready)
        {
            return AcceptResult::WouldBlock;
        }
        _seen->packetThread = QThread::currentThread();
        if (callbacks.output)
        {
            callbacks.output(std::move(input));
        }
        callbacks.completed({});
        return AcceptResult::Accepted;
    }
    void cancel(std::function<void()> ready) override
    {
        if (!_stopped)
        {
            _stopped = true;
            ++_seen->stops;
            _seen->stopThread = QThread::currentThread();
        }
        if (ready)
        {
            ready();
        }
    }

private:
    std::shared_ptr<Seen> _seen;
    bool                  _ready   = false;
    bool                  _stopped = false;
};
} // namespace

class LineflowLifecycleTests final : public QObject
{
    Q_OBJECT
private slots:
    void directActivationAndCancellation()
    {
        Seen seen;
        Lifecycle::observation = &seen;
        lf::Registry registry;
        registry.add<Lifecycle>();
        QString error;
        auto    instance = registry.types().first().create({}, {}, &error);
        QVERIFY2(instance, qPrintable(error));
        int                    completions = 0;
        ::Processor::Callbacks callbacks;
        callbacks.completed = [&](QString) { ++completions; };
        QCOMPARE(instance->accept({QByteArray("x"), 0}, callbacks), ::Processor::AcceptResult::WouldBlock);
        QCOMPARE(completions, 0);
        QList<QByteArray> packets;
        instance->setOutputHandler([&](::Processor::Chunk chunk) { packets.append(chunk.bytes); });
        bool ready = false;
        instance->activate([&](QString result) {
            error = result;
            ready = true;
        });
        QVERIFY(ready);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(packets, QList<QByteArray> {QByteArray("ready:")});
        QCOMPARE(seen.starts.load(), 1);
        QCOMPARE(instance->accept({QByteArray("x"), 0}, callbacks), ::Processor::AcceptResult::Accepted);
        QCOMPARE(completions, 1);
        int acknowledgements = 0;
        instance->cancel([&] { ++acknowledgements; });
        instance->cancel([&] { ++acknowledgements; });
        QCOMPARE(acknowledgements, 2);
        QCOMPARE(seen.stops.load(), 1);
        QCOMPARE(instance->accept({{}, 0}, callbacks), ::Processor::AcceptResult::Rejected);
    }
    void failedStartDoesNotAdmitPackets()
    {
        Seen seen;
        Lifecycle::observation = &seen;
        lf::Registry registry;
        registry.add<Lifecycle>();
        QString error;
        auto    instance = registry.types().first().create(
            {
                {"fail", true}
        },
            {},
            &error);
        QVERIFY(instance);
        instance->activate([&](QString result) { error = result; });
        QVERIFY(!error.isEmpty());
        int                    completed = 0;
        ::Processor::Callbacks callbacks;
        callbacks.completed = [&](QString) { ++completed; };
        QVERIFY(instance->accept({{}, 0}, callbacks) != ::Processor::AcceptResult::Accepted);
        QCOMPARE(completed, 0);
        instance->cancel({});
        QCOMPARE(seen.stops.load(), 1);
    }
    void workerUnwindsNestedStartFailure()
    {
        Seen seen;
        Lifecycle::observation = &seen;
        lf::Registry nodes;
        nodes.add<Lifecycle>();
        ProcessorRegistry registry;
        registry.registerType("fixture", nodes.types().first());
        QVariantMap child {
            {         "name",                    "failing"},
            {         "type",                  "lifecycle"},
            {         "lane",                         "rx"},
            {"configuration", QVariantMap {{"fail", true}}}
        };
        ProcessorRegistry::Definition graph {
            "graph",
            "Lifecycle graph",
            "lineflow",
            {{"channels", 1}, {"nodes", QVariantList {child}}},
            {},
            {},
            {},
            {}
        };
        QString error;
        QVERIFY2(registry.publishDefinitions("test", {graph}, &error), qPrintable(error));
        auto prepared = registry.prepare("graph", {}, {}, &error);
        QVERIFY2(prepared, qPrintable(error));
        auto worker = ThreadedProcessor::create(prepared, {}, &error);
        QVERIFY(!worker);
        QVERIFY2(error.contains("startup failed"), qPrintable(error));
        QTRY_COMPARE(seen.stops.load(), 1);
        QCOMPARE(seen.starts.load(), 1);
        QCOMPARE(seen.startThread.load(), seen.stopThread.load());
        prepared.reset();
        QTRY_VERIFY(registry.canRemoveOwner("fixture"));
    }

    void workerServicesDelayedActivationAndRetiresGenerations()
    {
        ProcessorRegistry      registry;
        auto                   seen = std::make_shared<Seen>();
        ProcessorCatalog::Type type;
        type.id    = "delayed";
        type.title = "Delayed";
        type.settingsSchema
            = "version: 1\ntype: termaster.settings-schema\ndescription: Delayed\ncontent:\n  type: object\n  properties: {}\n";
        type.create = [seen](const QVariantMap&, const ::Processor::Limits&, QString*) {
            return std::make_unique<Delayed>(seen);
        };
        registry.registerType("lifecycle", std::move(type));
        for (int generation = 0; generation < 2; ++generation)
        {
            QString error;
            auto    worker = ThreadedProcessor::create(registry.prepare("delayed", {}, {}), {}, &error);
            QVERIFY2(worker, qPrintable(error));
            bool                   completed = false;
            ::Processor::Callbacks callbacks;
            callbacks.completed = [&](QString result) {
                error     = result;
                completed = true;
            };
            bool admitted = false;
            QTRY_VERIFY(
                admitted
                || (admitted = worker->accept({QByteArray("x"), 0}, callbacks) == ::Processor::AcceptResult::Accepted));
            QTRY_VERIFY(completed);
            QVERIFY(error.isEmpty());
            bool stopped = false;
            worker->cancel([&] { stopped = true; });
            QTRY_VERIFY(stopped);
            QCOMPARE(seen->stops.load(), generation + 1);
            QVERIFY(seen->startThread.load() != QThread::currentThread());
            QCOMPARE(seen->startThread.load(), seen->packetThread.load());
            QCOMPARE(seen->startThread.load(), seen->stopThread.load());
        }
        QCOMPARE(seen->starts.load(), 2);
    }
};
QTEST_GUILESS_MAIN(LineflowLifecycleTests)
#include "LineflowLifecycleTests.moc"
