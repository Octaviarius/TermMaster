#include "Codeflow.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <Termaster/Core/Processing/NativeProcessors.h>
#include <Termaster/Core/Processing/ThreadedProcessor.h>
#include <atomic>
#include <functional>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#endif

namespace
{
bool waitUntil(const std::function<bool()>& condition, int milliseconds = 7000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds)
    {
        if (condition())
        {
            return true;
        }
        QTest::qWait(10);
    }
    return condition();
}

bool alive(qint64 pid)
{
    if (pid <= 0)
    {
        return false;
    }
#ifdef Q_OS_WIN
    const auto handle = OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid));
    if (!handle)
    {
        return false;
    }
    const bool running = WaitForSingleObject(handle, 0) == WAIT_TIMEOUT;
    CloseHandle(handle);
    return running;
#else
    return ::kill(pid_t(pid), 0) == 0 || errno == EPERM;
#endif
}

QString source(const QString& body = "return data", const QString& declarations = {}, const QString& imports = {})
{
    return imports
         + "\nfrom termaster import Processor, Property, Input, Output, Node, handles\n"
           "class Codeflow(Processor):\n"
         + declarations
         + "    incoming = Input(bytes)\n    outgoing = Output(bytes)\n"
           "    @handles(incoming, output=outgoing)\n    async def process(self, data):\n        "
         + body + "\n";
}

struct Invocation
{
    QList<Processor::Chunk> outputs;
    QString                 error;
    bool                    completed = false;
    Processor::AcceptResult accepted  = Processor::AcceptResult::Rejected;

    QByteArray joined() const
    {
        QByteArray bytes;
        for (const auto& output : outputs)
        {
            bytes += output.bytes;
        }
        return bytes;
    }
};

std::shared_ptr<Invocation> invoke(Processor& processor, const QByteArray& data, int port = 0)
{
    auto result = std::make_shared<Invocation>();
    waitUntil([&] {
        result->accepted = processor.accept({data, port},
                                            {[result](Processor::Chunk output) {
                                                 result->outputs.append(std::move(output));
                                             },
                                             [result](QString error) {
                                                 result->error     = std::move(error);
                                                 result->completed = true;
                                             }});
        return result->accepted != Processor::AcceptResult::WouldBlock;
    });
    if (result->accepted == Processor::AcceptResult::Accepted)
    {
        waitUntil([&] { return result->completed; });
    }
    return result;
}

/** Synthetic backpressure consumes nothing until the second admission attempt. */
class BusyOnceProcessor final : public Processor
{
public:
    explicit BusyOnceProcessor(std::shared_ptr<std::atomic_int> attempts) : _attempts(std::move(attempts))
    {
    }
    QVariantMap configuration() const override
    {
        return {};
    }
    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        if (++*_attempts == 1)
        {
            return AcceptResult::WouldBlock;
        }
        callbacks.output(std::move(input));
        callbacks.completed({});
        return AcceptResult::Accepted;
    }
    void cancel(std::function<void()> done) override
    {
        if (done)
        {
            done();
        }
    }

private:
    std::shared_ptr<std::atomic_int> _attempts;
};

class Fixture
{
public:
    ProcessorRegistry                 registry;
    QString                           error;
    QList<std::shared_ptr<Processor>> instances;

    Fixture()
    {
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
    }

    ~Fixture()
    {
        for (const auto& processor : instances)
        {
            auto stopped = std::make_shared<bool>(false);
            processor->cancel([stopped] { *stopped = true; });
            waitUntil([stopped] { return *stopped; });
        }
        instances.clear();
        registry.shutdown(7000, &error);
    }

    QVariantMap definition(const QString& code, const QString& id = "script", QVariantMap options = {})
    {
        options.insert("code", code);
        options.insert("python", Codeflow::defaultPython());
        const auto description = Codeflow::inspect(options, &error);
        if (description.isEmpty())
        {
            return {};
        }
        return Codeflow::definition(id, id, options, description);
    }

    bool publish(const QVariantMap& definitions)
    {
        const auto parsed = ProcessorRegistry::parseDefinitions(definitions, &error);
        return parsed && registry.publishDefinitions("workspace", *parsed, &error);
    }

    std::shared_ptr<const ProcessorRegistry::Prepared> prepare(const QString& code, QVariantMap options = {})
    {
        const auto item = definition(code, "script", options);
        if (item.isEmpty()
            || !publish({
                {"script", item}
        }))
        {
            return {};
        }
        return registry.prepare("script", {}, {}, &error);
    }

    std::shared_ptr<Processor> instantiate(std::shared_ptr<const ProcessorRegistry::Prepared> prepared)
    {
        auto processor = ThreadedProcessor::create(std::move(prepared), {}, &error);
        if (processor)
        {
            instances.append(processor);
        }
        return processor;
    }
};
} // namespace

class CodeflowTests final : public QObject
{
    Q_OBJECT
private slots:
    void publishedChildExample()
    {
        QFile recipe(QFINDTESTDATA("../../../examples/LineflowNodes/Python/Child.py"));
        QVERIFY2(recipe.open(QIODevice::ReadOnly), qPrintable(recipe.errorString()));
        Fixture    fixture;
        const auto prepared = fixture.prepare(QString::fromUtf8(recipe.readAll()),
                                              {
                                                  {"executionMode", "process"}
        });
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        const auto result = invoke(*processor, QByteArray::fromHex("00ffaa"));
        QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
        QCOMPARE(result->outputs.size(), 1);
        QCOMPARE(result->outputs.first().port, 0);
        QCOMPARE(result->joined(), QByteArray("00FFAA"));
    }

    void returnedPacketWaitsForDownstreamAdmission_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("process") << QString("process");
        QTest::newRow("embedded") << QString("embedded");
    }

    void returnedPacketWaitsForDownstreamAdmission()
    {
        QFETCH(QString, mode);
        Fixture    fixture;
        const auto prepared = fixture.prepare(source("return data"),
                                              {
                                                  {"executionMode", mode},
                                                  {    "timeoutMs", 4000}
        });
        if (!prepared && mode == "embedded" && fixture.error.contains("unavailable in this build"))
        {
            QSKIP("Optional embedded runtime was not built");
        }
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        struct Sink
        {
            bool                    blocked       = true;
            int                     attempts      = 0;
            int                     completions   = 0;
            int                     legacyOutputs = 0;
            QString                 error;
            QList<Processor::Chunk> packets;
            std::function<void()>   wake;
        };
        auto                 sink = std::make_shared<Sink>();
        Processor::Callbacks callbacks;
        callbacks.output    = [sink](Processor::Chunk) { ++sink->legacyOutputs; };
        callbacks.completed = [sink](QString error) {
            sink->error = std::move(error);
            ++sink->completions;
        };
        callbacks.admit = [sink](const Processor::Chunk& packet, std::function<void()> wake) {
            ++sink->attempts;
            if (sink->blocked)
            {
                sink->wake = std::move(wake);
                return Processor::Admission::WouldBlock;
            }
            sink->packets.append(packet);
            return Processor::Admission::Accepted;
        };
        const QByteArray packet("A\0\xff", 3);
        QCOMPARE(processor->accept({packet, 0}, callbacks), Processor::AcceptResult::Accepted);
        QVERIFY(waitUntil([&] { return bool(sink->wake); }));
        const auto attempts = sink->attempts;
        QTest::qWait(50);
        QCOMPARE(sink->attempts, attempts);
        QCOMPARE(sink->completions, 0);
        QVERIFY(sink->packets.isEmpty());
        QCOMPARE(sink->legacyOutputs, 0);
        QCOMPARE(processor->accept({packet, 0}, {}), Processor::AcceptResult::WouldBlock);
        auto wake     = sink->wake;
        sink->blocked = false;
        wake();
        wake();
        QVERIFY(waitUntil([&] { return sink->completions == 1; }));
        QVERIFY2(sink->error.isEmpty(), qPrintable(sink->error));
        QCOMPARE(sink->packets.size(), 1);
        QCOMPARE(sink->packets.first().bytes, packet);
        QCOMPARE(sink->packets.first().port, 0);
        wake();
        QTest::qWait(30);
        QCOMPARE(sink->completions, 1);
        QCOMPARE(sink->packets.size(), 1);
        QCOMPARE(sink->legacyOutputs, 0);
        const auto next = invoke(*processor, "next");
        QVERIFY2(next->completed && next->error.isEmpty(), qPrintable(next->error));
        QCOMPARE(next->joined(), QByteArray("next"));

        sink->blocked = true;
        sink->wake    = {};
        QCOMPARE(processor->accept({QByteArray("cancelled"), 0}, callbacks), Processor::AcceptResult::Accepted);
        QVERIFY(waitUntil([&] { return bool(sink->wake); }));
        auto stale   = sink->wake;
        auto stopped = std::make_shared<bool>(false);
        processor->cancel([stopped] { *stopped = true; });
        QVERIFY(waitUntil([stopped] { return *stopped; }));
        sink->blocked = false;
        stale();
        stale();
        QTest::qWait(50);
        QCOMPARE(sink->completions, 1);
        QCOMPARE(sink->packets.size(), 1);
        QCOMPARE(sink->legacyOutputs, 0);
        QCOMPARE(processor->accept({packet, 0}, {}), Processor::AcceptResult::Rejected);
    }

    void sharedPacketConformanceAcrossRuntimes_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("process") << QString("process");
        QTest::newRow("embedded") << QString("embedded");
    }

    void sharedPacketConformanceAcrossRuntimes()
    {
        QFETCH(QString, mode);
        QFile input(QFINDTESTDATA("../Python/SdkConformance.json"));
        QVERIFY2(input.open(QIODevice::ReadOnly), qPrintable(input.errorString()));
        QJsonParseError parseError;
        const auto      document = QJsonDocument::fromJson(input.readAll(), &parseError);
        QCOMPARE(parseError.error, QJsonParseError::NoError);
        const auto cases = document.object().value("cases").toVariant().toList();
        QVERIFY(!cases.isEmpty());
        const QMap<QString, QString> scripts {
            {        "identity",                                                               source()},
            {            "many",                            source("return [b'', data, b'\\x00\\xff']")},
            {           "mixed",                     source("self.outgoing(data)\n        return data")},
            {  "invalid-result",                                             source("return 'invalid'")},
            {"throw-after-emit", source("self.outgoing(data)\n        raise RuntimeError('synthetic')")},
            {          "paired",                                              QString::fromUtf8(R"PY(
from termaster import *
class Codeflow(Processor):
    tx = Input(flow='tx')
    txout = Output(flow='tx')
    rx = Input(flow='rx')
    rxout = Output(flow='rx')
    @handles(tx, output=txout)
    def send(self, data): return b'tx' + data
    @handles(rx, output=rxout)
    def receive(self, data): return b'rx' + data
)PY")}
        };
        Fixture     fixture;
        QVariantMap definitions;
        for (auto it = scripts.cbegin(); it != scripts.cend(); ++it)
        {
            const auto definition = fixture.definition(it.value(),
                                                       it.key(),
                                                       {
                                                           {"executionMode", mode}
            });
            if (definition.isEmpty() && mode == "embedded" && fixture.error.contains("unavailable in this build"))
            {
                QSKIP("Optional embedded runtime was not built");
            }
            QVERIFY2(!definition.isEmpty(), qPrintable(fixture.error));
            definitions.insert(it.key(), definition);
        }
        QVERIFY2(fixture.publish(definitions), qPrintable(fixture.error));
        QMap<QString, std::shared_ptr<Processor>> instances;
        for (const auto& value : cases)
        {
            const auto test = value.toMap();
            const auto id   = test.value("node").toString();
            QVERIFY2(scripts.contains(id), qPrintable("Missing conformance script: " + id));
            if (!instances.contains(id))
            {
                const auto prepared = fixture.registry.prepare(id, {}, {}, &fixture.error);
                QVERIFY2(prepared, qPrintable(fixture.error));
                const auto processor = fixture.instantiate(prepared);
                QVERIFY2(processor, qPrintable(fixture.error));
                instances.insert(id, processor);
            }
            struct Observation
            {
                QVariantList packets;
                QStringList  order;
                QString      error;
                bool         done = false;
            };
            auto                    result   = std::make_shared<Observation>();
            const auto              packet   = test.value("input").toMap();
            Processor::AcceptResult accepted = Processor::AcceptResult::WouldBlock;
            QVERIFY(waitUntil([&] {
                accepted = instances.value(id)->accept({QByteArray::fromHex(packet.value("hex").toByteArray()),
                                                        packet.value("port").toInt()},
                                                       {[result](Processor::Chunk output) {
                                                            result->packets.append(QVariantMap {
                                                                {"port",                               output.port},
                                                                { "hex", QString::fromLatin1(output.bytes.toHex())}
                                                            });
                                                            result->order.append("output");
                                                        },
                                                        [result](QString error) {
                                                            result->error = std::move(error);
                                                            result->order.append("done");
                                                            result->done = true;
                                                        }});
                return accepted != Processor::AcceptResult::WouldBlock;
            }));
            QCOMPARE(accepted, Processor::AcceptResult::Accepted);
            QVERIFY2(waitUntil([&] { return result->done; }), qPrintable(test.value("id").toString()));
            const auto expected = test.value("expected").toMap();
            QCOMPARE(result->packets, expected.value("packets").toList());
            QCOMPARE(result->order, expected.value("completionOrder").toStringList());
            const auto category = expected.value("errorCategory").toString();
            if (category == "none")
            {
                QVERIFY2(result->error.isEmpty(), qPrintable(result->error));
            }
            else if (category == "mixed-results")
            {
                QVERIFY2(result->error.contains("mix explicit"), qPrintable(result->error));
            }
            else if (category == "invalid-packet")
            {
                QVERIFY2(result->error.contains("packet must be"), qPrintable(result->error));
            }
            else if (category == "handler-exception")
            {
                QVERIFY2(result->error.contains("RuntimeError") && result->error.contains("synthetic"),
                         qPrintable(result->error));
            }
            else
            {
                QFAIL(qPrintable("Unknown conformance error category: " + category));
            }
        }
    }

    void declaredChildAliasesAndPacketForms()
    {
        Fixture    fixture;
        const auto code       = QString::fromUtf8(R"PY(
from termaster import Processor, Input, Output, Node, handles
class Codeflow(Processor):
    incoming = Input()
    outgoing = Output()
    frames = Node('native.framer', ending='\\n', includeEnding=False)
    first = Node('native.hex-encoder', separator='', letterCase='upper')
    second = Node('native.hex-encoder', separator='', letterCase='upper')
    @handles(incoming, output=outgoing)
    async def process(self, data):
        results = []
        for frame in await self.frames.process(data):
            results.extend(await self.first.process(frame))
            for packet in await self.second.process(frame, with_ports=True):
                assert packet.port == 0
                results.append(packet.data)
        return results
)PY");
        const auto definition = fixture.definition(code);
        QVERIFY2(!definition.isEmpty(), qPrintable(fixture.error));
        QVERIFY(fixture.publish({
            {"script", definition}
        }));
        const QVariantMap overrides {
            {"children",
             QVariantMap {{"first", QVariantMap {{"letterCase", "lower"}}},
                          {"second", QVariantMap {{"separator", ":"}}}}}
        };
        const auto prepared = fixture.registry.prepare("script", overrides, {}, &fixture.error);
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        const auto split = invoke(*processor, QByteArray("\xab", 1));
        QVERIFY2(split->completed && split->error.isEmpty(), qPrintable(split->error));
        QVERIFY(split->outputs.isEmpty());
        const auto joined = invoke(*processor, QByteArray("\xcd\n\xef\n", 4));
        QVERIFY2(joined->completed && joined->error.isEmpty(), qPrintable(joined->error));
        QCOMPARE(joined->outputs.size(), 4);
        QCOMPARE(joined->outputs[0].bytes, QByteArray("abcd"));
        QCOMPARE(joined->outputs[1].bytes, QByteArray("AB:CD"));
        QCOMPARE(joined->outputs[2].bytes, QByteArray("ef"));
        QCOMPARE(joined->outputs[3].bytes, QByteArray("EF"));
    }

    void pairedAckLifecycle_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("process") << QString("process");
        QTest::newRow("embedded") << QString("embedded");
    }

    void pairedAckLifecycle()
    {
        QFETCH(QString, mode);
        Fixture    fixture;
        const auto code     = QString::fromUtf8(R"PY(
import asyncio
from termaster import Processor, Input, Output, handles
class Codeflow(Processor):
    rx = Input(flow='rx')
    tx = Input(flow='tx')
    terminal = Output(flow='rx')
    device = Output(flow='tx')
    def start(self):
        self.ack = asyncio.Event()
        self.pending = None
        self.sequence = 0
    @handles(tx)
    async def transmit(self, data):
        self.sequence += 1
        self.pending = self.sequence
        self.ack.clear()
        try:
            await self.device(b'REQ:' + str(self.pending).encode() + b':' + data)
            await asyncio.wait_for(self.ack.wait(), 1.5)
        finally:
            self.pending = None
    @handles(rx, output=terminal)
    def receive(self, data):
        if data.startswith(b'ACK:'):
            if data == b'ACK:' + str(self.pending).encode():
                self.ack.set()
            return None
        return data
)PY");
        const auto prepared = fixture.prepare(code,
                                              {
                                                  {"executionMode", mode},
                                                  {    "timeoutMs", 4000}
        });
        if (!prepared && mode == "embedded" && fixture.error.contains("unavailable in this build"))
        {
            QSKIP("Optional embedded runtime was not built");
        }
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        auto begin = [&](const QByteArray& data) {
            auto result      = std::make_shared<Invocation>();
            result->accepted = processor->accept({data, 1},
                                                 {[result](Processor::Chunk packet) {
                                                      result->outputs.append(std::move(packet));
                                                  },
                                                  [result](QString error) {
                                                      result->error     = std::move(error);
                                                      result->completed = true;
                                                  }});
            return result;
        };
        auto publishedBeforeCompletion = std::make_shared<bool>(false);
        // The earliest possible reply is submitted from the Tx publication callback.
        auto first                     = std::make_shared<Invocation>();
        auto early                     = std::make_shared<Invocation>();
        first->accepted = processor
                              ->accept({QByteArray("hello"), 1},
                                       {[first, early, processor, publishedBeforeCompletion](Processor::Chunk packet) {
                                            *publishedBeforeCompletion = !first->completed;
                                            first->outputs.append(std::move(packet));
                                            early->accepted = processor->accept({QByteArray("ACK:1"), 0},
                                                                                {[early](Processor::Chunk output) {
                                                                                     early->outputs.append(
                                                                                         std::move(output));
                                                                                 },
                                                                                 [early](QString error) {
                                                                                     early->error = std::move(error);
                                                                                     early->completed = true;
                                                                                 }});
                                        },
                                        [first](QString error) {
                                            first->error     = std::move(error);
                                            first->completed = true;
                                        }});
        QCOMPARE(first->accepted, Processor::AcceptResult::Accepted);
        QVERIFY(waitUntil([&] { return first->completed && early->completed; }));
        QCOMPARE(early->accepted, Processor::AcceptResult::Accepted);
        QVERIFY(*publishedBeforeCompletion);
        QVERIFY2(first->error.isEmpty(), qPrintable(first->error));
        QVERIFY(early->error.isEmpty());
        QCOMPARE(first->joined(), QByteArray("REQ:1:hello"));
        QCOMPARE(first->outputs.first().port, 1);
        QVERIFY(early->outputs.isEmpty());

        auto waiting = begin("missing");
        QCOMPARE(waiting->accepted, Processor::AcceptResult::Accepted);
        QVERIFY(waitUntil([&] { return !waiting->outputs.isEmpty(); }));
        QVERIFY(!waiting->completed);
        const auto ordinary = invoke(*processor, QByteArray("ordinary\0", 9), 0);
        QVERIFY(ordinary->completed && ordinary->error.isEmpty());
        QCOMPARE(ordinary->joined(), QByteArray("ordinary\0", 9));
        QCOMPARE(ordinary->outputs.first().port, 0);
        for (const auto& reply : {QByteArray("ACK:1"), QByteArray("ACK:999")})
        {
            const auto unrelated = invoke(*processor, reply, 0);
            QVERIFY(unrelated->completed && unrelated->error.isEmpty());
            QVERIFY(unrelated->outputs.isEmpty());
            QVERIFY(!waiting->completed);
        }
        QVERIFY(waitUntil([&] { return waiting->completed; }));
        QVERIFY2(waiting->error.contains("TimeoutError"), qPrintable(waiting->error));
        QCOMPARE(waiting->outputs.size(), 1);
        QCOMPARE(waiting->joined(), QByteArray("REQ:2:missing"));
        const auto late = invoke(*processor, "ACK:2", 0);
        QVERIFY(late->completed && late->error.isEmpty());
        QVERIFY(late->outputs.isEmpty());

        auto stoppedInvocation = begin("stop");
        QCOMPARE(stoppedInvocation->accepted, Processor::AcceptResult::Accepted);
        QVERIFY(waitUntil([&] { return !stoppedInvocation->outputs.isEmpty(); }));
        QVERIFY(!stoppedInvocation->completed);
        auto stopped = std::make_shared<bool>(false);
        processor->cancel([stopped] { *stopped = true; });
        QVERIFY(waitUntil([stopped] { return *stopped; }));
        QTest::qWait(1600);
        QVERIFY(!stoppedInvocation->completed);
        QCOMPARE(stoppedInvocation->outputs.size(), 1);
        QCOMPARE(stoppedInvocation->joined(), QByteArray("REQ:3:stop"));
        QCOMPARE(waiting->outputs.size(), 1);
    }

    void producerThreadWithoutInput_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("separate-process") << QString("process");
        QTest::newRow("embedded") << QString("embedded");
    }

    void producerThreadWithoutInput()
    {
        QFETCH(QString, mode);
        Fixture    fixture;
        const auto code     = QString::fromUtf8(R"PY(
import threading
from termaster import Processor, Input, Output, handles, SendStatus
class Codeflow(Processor):
    incoming = Input()
    output = Output()
    @handles(incoming, output=output)
    def process(self, data):
        raise AssertionError('Producer test must not submit input')
    def start(self):
        self.ctx.create_thread(self.produce)
    def produce(self, stop):
        assert isinstance(stop, threading.Event)
        for packet in (b'', b'A\x00\xff'):
            data = bytearray(packet)
            result = self.output(memoryview(data))
            assert result.status == SendStatus.Accepted
            data[:] = b'X' * len(data)
        while not stop.wait(0.01):
            result = self.output(b'tick')
            assert result.status in (SendStatus.Accepted, SendStatus.WouldBlock, SendStatus.Closed)
            if result.status == SendStatus.Closed:
                return
)PY");
        const auto prepared = fixture.prepare(code,
                                              {
                                                  {"executionMode", mode}
        });
        if (!prepared && mode == "embedded" && fixture.error.contains("unavailable in this build"))
        {
            QSKIP("Optional embedded runtime was not built");
        }
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        struct Observation
        {
            QList<Processor::Chunk> packets;
            QString                 error;
            bool                    ownerThread = true;
        };
        auto  observation = std::make_shared<Observation>();
        auto* owner       = QThread::currentThread();
        processor->setOutputHandler([observation, owner](Processor::Chunk packet) {
            observation->ownerThread &= QThread::currentThread() == owner;
            observation->packets.append(std::move(packet));
        });
        processor->setErrorHandler([observation, owner](QString error) {
            observation->ownerThread &= QThread::currentThread() == owner;
            observation->error        = std::move(error);
        });
        QVERIFY2(waitUntil([&] { return observation->packets.size() >= 3 || !observation->error.isEmpty(); }),
                 "Producer did not publish without input");
        QVERIFY2(observation->error.isEmpty(), qPrintable(observation->error));
        QVERIFY(observation->ownerThread);
        QCOMPARE(observation->packets[0].bytes, QByteArray());
        QCOMPARE(observation->packets[1].bytes, QByteArray("A\0\xff", 3));
        QCOMPARE(observation->packets[0].port, 0);
        QCOMPARE(observation->packets[1].port, 0);
        auto stopped = std::make_shared<bool>(false);
        processor->cancel([stopped] { *stopped = true; });
        QVERIFY(waitUntil([stopped] { return *stopped; }));
        const auto count = observation->packets.size();
        QTest::qWait(100);
        QCOMPARE(observation->packets.size(), count);
        QVERIFY2(observation->error.isEmpty(), qPrintable(observation->error));
    }

    void executionModesUseActualFactory_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<int>("channels");
        QTest::addColumn<bool>("inlineCode");
        for (const auto& mode : {QString("process"), QString("embedded")})
        {
            for (const int channels : {1, 2})
            {
                for (const bool inlineCode : {false, true})
                {
                    const auto name = QString("%1-%2-%3").arg(mode).arg(channels).arg(inlineCode);
                    QTest::newRow(qPrintable(name)) << mode << channels << inlineCode;
                }
            }
        }
    }

    void executionModesUseActualFactory()
    {
        QFETCH(QString, mode);
        QFETCH(int, channels);
        QFETCH(bool, inlineCode);
        Fixture fixture;
        auto    code = Codeflow::templateSource(channels);
        code.prepend("import os\n");
        code.replace("return self.prefix.encode(\"utf-8\") + data", "return str(os.getpid()).encode() + b'|' + data");
        const auto checked = fixture.definition(code,
                                                "script",
                                                {
                                                    {"executionMode", mode}
        });
        if (checked.isEmpty() && mode == "embedded" && fixture.error.contains("unavailable in this build"))
        {
            QSKIP("Optional embedded runtime was not built");
        }
        QVERIFY2(!checked.isEmpty(), qPrintable(fixture.error));
        QCOMPARE(checked.value("source").toMap().value("executionMode").toString(), mode);
        std::shared_ptr<const ProcessorRegistry::Prepared> prepared;
        if (inlineCode)
        {
            const auto config = Codeflow::inlineConfiguration(checked);
            QCOMPARE(config.value("source").toMap().value("executionMode").toString(), mode);
            prepared = fixture.registry.prepare(channels == 1 ? "native.python-code" : "native.duplex-python-code",
                                                config,
                                                {},
                                                &fixture.error);
        }
        else
        {
            QVERIFY2(fixture.publish({
                         {"script", checked}
            }),
                     qPrintable(fixture.error));
            prepared = fixture.registry.prepare("script", {}, {}, &fixture.error);
        }
        QVERIFY2(prepared, qPrintable(fixture.error));
        for (int generation = 0; generation < 2; ++generation)
        {
            const auto processor = fixture.instantiate(prepared);
            QVERIFY2(processor, qPrintable(fixture.error));
            const QByteArray packet("A\0\xff", 3);
            const auto       result = invoke(*processor, packet);
            QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
            const auto separator = result->joined().indexOf('|');
            QVERIFY(separator > 0);
            const auto pid = result->joined().left(separator).toLongLong();
            QCOMPARE(pid == QCoreApplication::applicationPid(), mode == "embedded");
            QCOMPARE(result->joined().mid(separator + 1), packet);
            if (channels == 2)
            {
                const auto tx = invoke(*processor, packet, 1);
                QVERIFY2(tx->completed && tx->error.isEmpty(), qPrintable(tx->error));
                QCOMPARE(tx->joined(), packet);
                QCOMPARE(tx->outputs.first().port, 1);
            }
            auto stopped = std::make_shared<bool>(false);
            processor->cancel([stopped] { *stopped = true; });
            QVERIFY(waitUntil([stopped] { return *stopped; }));
            QCOMPARE(processor->accept({packet, 0}, {}), Processor::AcceptResult::Rejected);
        }
    }

    void executionHelpRecovery_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QString>("body");
        QTest::addColumn<QString>("diagnostic");

        QTest::newRow("deadline") << QString("process")
                                  << QString("import time\n        time.sleep(1)\n        return data")
                                  << QString("deadline exceeded");
        QTest::newRow("exception") << QString("embedded") << QString("raise ValueError('bad packet')")
                                   << QString("bad packet");
    }

    void executionHelpRecovery()
    {
        QFETCH(QString, mode);
        QFETCH(QString, body);
        QFETCH(QString, diagnostic);

        QVariantMap options {
            {"executionMode", mode}
        };
        if (mode == "process")
        {
            options.insert("timeoutMs", 150);
        }

        Fixture fixture;
        {
            const auto prepared = fixture.prepare(source(body), options);
            if (!prepared && mode == "embedded" && fixture.error.contains("unavailable in this build"))
            {
                QSKIP("Optional embedded runtime was not built");
            }
            QVERIFY2(prepared, qPrintable(fixture.error));
            auto processor = fixture.instantiate(prepared);
            QVERIFY2(processor, qPrintable(fixture.error));

            const auto failed = invoke(*processor, "hello");
            QVERIFY(failed->completed);
            QVERIFY(failed->outputs.isEmpty());
            QVERIFY2(failed->error.contains(diagnostic), qPrintable(failed->error));

            auto stopped = std::make_shared<bool>(false);
            processor->cancel([stopped] { *stopped = true; });
            QVERIFY(waitUntil([stopped] { return *stopped; }));
            fixture.instances.clear();
        }

        const auto corrected = fixture.prepare(source("return data"), options);
        QVERIFY2(corrected, qPrintable(fixture.error));
        const auto restarted = fixture.instantiate(corrected);
        QVERIFY2(restarted, qPrintable(fixture.error));

        const auto result = invoke(*restarted, "hello");
        QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
        QCOMPARE(result->outputs.size(), 1);
        QCOMPARE(result->joined(), QByteArray("hello"));
    }

    void startupFailureReachesErrorChannel_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("process") << QString("process");
        QTest::newRow("embedded") << QString("embedded");
    }

    void startupFailureReachesErrorChannel()
    {
        QFETCH(QString, mode);
        Fixture    fixture;
        const auto prepared = fixture.prepare(
            source("return data", "    def start(self):\n        raise RuntimeError('Synthetic startup failure')\n"),
            {
                {"executionMode", mode}
        });
        if (!prepared && mode == "embedded" && fixture.error.contains("unavailable in this build"))
        {
            QSKIP("Optional embedded runtime was not built");
        }
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        auto failure = std::make_shared<QString>();
        processor->setErrorHandler([failure](QString error) { *failure = std::move(error); });
        QVERIFY2(waitUntil([failure] { return failure->contains("Synthetic startup failure"); }), qPrintable(*failure));
    }

    void mixedInlineEmbeddedFactoriesShareOwner()
    {
        Fixture fixture;
        QString error;
        if (Codeflow::inspect(
                {
                    {         "code",   source()},
                    {"executionMode", "embedded"}
        },
                &error)
                .isEmpty()
            && error.contains("unavailable in this build"))
        {
            QSKIP("Optional embedded runtime was not built");
        }
        const QVariantMap configuration {
            {"source", QVariantMap {{"executionMode", "embedded"}}}
        };
        const auto single = fixture.registry.prepare("native.python-code", configuration, {}, &fixture.error);
        const auto duplex = fixture.registry.prepare("native.duplex-python-code", configuration, {}, &fixture.error);
        QVERIFY2(single && duplex, qPrintable(fixture.error));
        const auto first  = fixture.instantiate(single);
        const auto second = fixture.instantiate(duplex);
        QVERIFY2(first && second, qPrintable(fixture.error));
        const QByteArray packet("\0\xff", 2);
        const auto       firstResult  = invoke(*first, packet);
        const auto       secondResult = invoke(*second, packet, 1);
        QVERIFY2(firstResult->completed && firstResult->error.isEmpty(), qPrintable(firstResult->error));
        QVERIFY2(secondResult->completed && secondResult->error.isEmpty(), qPrintable(secondResult->error));
        QCOMPARE(firstResult->joined(), packet);
        QCOMPARE(secondResult->joined(), packet);
    }

    void invalidArticleCannotReplaceCheckedRevision()
    {
        QString error;
        auto    code = Codeflow::templateSource(1);
        code.replace("## Usage", "{{node.diagram}}\n\n    {{node.diagram}}");
        const auto description = Codeflow::inspect(
            {
                {"code", code}
        },
            &error);
        QVERIFY(description.isEmpty());
        QVERIFY2(error.contains("repeated node directive"), qPrintable(error));
    }

    void unsupportedEmbeddedConfigurationRejectedBeforePublication()
    {
        QString error;
        auto    description = Codeflow::inspect(
            {
                {         "code",  source()},
                {"executionMode", "unknown"}
        },
            &error);
        QVERIFY(description.isEmpty());
        QVERIFY(error.contains("executionMode"));
        description = Codeflow::inspect(
            {
                {         "code",                                 source()},
                {"executionMode",                               "embedded"},
                {       "python", "missing-virtual-environment/python.exe"}
        },
            &error);
        QVERIFY(description.isEmpty());
        QVERIFY(!error.isEmpty());
        const auto valid = Codeflow::inspect(
            {
                {         "code",   source()},
                {"executionMode", "embedded"}
        },
            &error);
        if (valid.isEmpty() && error.contains("unavailable in this build"))
        {
            QSKIP("Optional embedded runtime was not built");
        }
        QVERIFY2(!valid.isEmpty(), qPrintable(error));
        description = Codeflow::inspect(
            {
                {"code", source("return data", "    child = Node('native.bypass')\n")},
                {"executionMode", "embedded"}
        },
            &error);
        QVERIFY(description.isEmpty());
        QVERIFY2(error.contains("Node children"), qPrintable(error));
    }

    void inlineNativeCatalogAndRoundtrip()
    {
        Fixture fixture;
        int     count = 0;
        for (const auto& type : fixture.registry.types())
        {
            if (Codeflow::isInline(type.id))
            {
                ++count;
                QCOMPARE(type.group, QString("General"));
                QCOMPARE(type.editor.value("inlineCode").toBool(), true);
                QCOMPARE(type.editor.value("channels").toInt(), type.inputCount);
                QCOMPARE(type.editor.value("helpTopic").toString(), QString("processing.codeflow"));
                const auto baseline = Codeflow::inlineDefinition("draft", "Custom", type.inputCount, type.defaults);
                QCOMPARE(baseline.value("kind").toString(), QString("codeflow"));
                QCOMPARE(baseline.value("source").toMap().value("description").toMap().value("inputs").toList().size(),
                         type.inputCount);
                const auto configuration = Codeflow::inlineConfiguration(baseline);
                QVERIFY(!configuration.value("source").toMap().contains("digest"));
                QCOMPARE(Codeflow::inlineConfiguration(
                             Codeflow::inlineDefinition("draft", "Custom", type.inputCount, configuration)),
                         configuration);
            }
        }
        QCOMPARE(count, 2);
        const auto embedded = Codeflow::inlineDefinition("draft",
                                                         "Custom",
                                                         1,
                                                         {
                                                             {"source",
                                                              QVariantMap {{"code", Codeflow::templateSource(1)},
                                                                           {"file", "missing.py"},
                                                                           {"digest", "old"}}}
        });
        QVERIFY(!embedded.value("source").toMap().contains("file"));
        QVERIFY(!embedded.value("source").toMap().contains("digest"));
        QVERIFY(!Codeflow::isInline("native.bypass"));
        QCOMPARE(fixture.registry.type("native.python-code")->title, QString::fromUtf8("Python Code (1×1)"));
        QCOMPARE(fixture.registry.type("native.duplex-python-code")->title, QString::fromUtf8("Python Code (2×2)"));
    }

    void inlineDefaultTemplatesAcrossExecutionModes_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<int>("channels");
        for (const auto& mode : {QString("process"), QString("embedded")})
        {
            for (const int channels : {1, 2})
            {
                QTest::newRow(qPrintable(QString("%1-%2x%2").arg(mode).arg(channels))) << mode << channels;
            }
        }
    }

    void inlineDefaultTemplatesAcrossExecutionModes()
    {
        QFETCH(QString, mode);
        QFETCH(int, channels);
        Fixture    fixture;
        const auto prepared = fixture.registry.prepare(channels == 1 ? "native.python-code" :
                                                                       "native.duplex-python-code",
                                                       {
                                                           {    "source", QVariantMap {{"executionMode", mode}}},
                                                           {"parameters",         QVariantMap {{"prefix", "P"}}}
        },
                                                       {},
                                                       &fixture.error);
        if (!prepared && mode == "embedded" && fixture.error.contains("unavailable in this build"))
        {
            QSKIP("Optional embedded runtime was not built");
        }
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        for (const auto& bytes : {QByteArray("A\0\xff", 3), QByteArray()})
        {
            const auto rx = invoke(*processor, bytes, 0);
            QVERIFY2(rx->completed && rx->error.isEmpty(), qPrintable(rx->error));
            QCOMPARE(rx->outputs.size(), 1);
            QCOMPARE(rx->outputs.first().port, 0);
            QCOMPARE(rx->joined(), QByteArray("P") + bytes);
            if (channels == 2)
            {
                const auto tx = invoke(*processor, bytes, 1);
                QVERIFY2(tx->completed && tx->error.isEmpty(), qPrintable(tx->error));
                QCOMPARE(tx->outputs.size(), 1);
                QCOMPARE(tx->outputs.first().port, 1);
                QCOMPARE(tx->joined(), bytes);
            }
        }
        auto stopped = std::make_shared<bool>(false);
        processor->cancel([stopped] { *stopped = true; });
        QVERIFY(waitUntil([stopped] { return *stopped; }));
        QCOMPARE(processor->accept({QByteArray("late"), 0}, {}), Processor::AcceptResult::Rejected);
    }

    void inlineNativeBinaryAndPairedPackets()
    {
        Fixture fixture;
        for (const auto& id : QStringList {"native.python-code", "native.duplex-python-code"})
        {
            const auto prepared = fixture.registry.prepare(id,
                                                           {
                                                               {"parameters", QVariantMap {{"prefix", "P"}}}
            },
                                                           {},
                                                           &fixture.error);
            QVERIFY2(prepared, qPrintable(fixture.error));
            const auto processor = fixture.instantiate(prepared);
            QVERIFY2(processor, qPrintable(fixture.error));
            const auto rx = invoke(*processor, QByteArray("\0x", 2));
            QVERIFY2(rx->completed && rx->error.isEmpty(), qPrintable(rx->error));
            QCOMPARE(rx->joined(), QByteArray("P\0x", 3));
            QCOMPARE(rx->outputs.first().port, 0);
            if (processor->inputCount() == 2)
            {
                const auto tx = invoke(*processor, {}, 1);
                QVERIFY2(tx->completed && tx->error.isEmpty(), qPrintable(tx->error));
                QCOMPARE(tx->outputs.size(), 1);
                QVERIFY(tx->outputs.first().bytes.isEmpty());
                QCOMPARE(tx->outputs.first().port, 1);
            }
        }
    }

    void inlineNativeOccurrencesShareHostButNotState()
    {
        Fixture    fixture;
        const auto code = source(
            "self.count = getattr(self, 'count', 0) + 1\n        return data + str(os.getpid()).encode() + b':' + str(self.count).encode() + b'|'",
            {},
            "import os");
        const auto checked = fixture.definition(code);
        QVERIFY2(!checked.isEmpty(), qPrintable(fixture.error));
        const auto         configuration = Codeflow::inlineConfiguration(checked);
        const QVariantList nodes {
            QVariantMap { {"name", "first"}, {"type", "native.python-code"}, {"configuration", configuration}},
            QVariantMap {{"name", "second"}, {"type", "native.python-code"}, {"configuration", configuration}}
        };
        const QVariantMap graph {
            {    "id",                        "graph"},
            {  "name",                        "Graph"},
            {  "kind",                     "lineflow"},
            {"source", QVariantMap {{"nodes", nodes}}}
        };
        QVERIFY2(fixture.publish({
                     {"graph", graph}
        }),
                 qPrintable(fixture.error));
        const auto prepared = fixture.registry.prepare("graph", {}, {}, &fixture.error);
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        for (int iteration = 1; iteration <= 2; ++iteration)
        {
            const auto result = invoke(*processor, {});
            QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
            const auto parts = result->joined().split('|');
            QCOMPARE(parts.size(), 3);
            QCOMPARE(parts[0], parts[1]);
            QCOMPARE(parts[0].split(':').last().toInt(), iteration);
            QVERIFY(parts[0].split(':').first().toLongLong() > 0);
        }
    }

    void inlineMalformedConfiguration_data()
    {
        QTest::addColumn<QVariantMap>("configuration");
        QTest::addColumn<QString>("reason");
        QTest::newRow("source-string") << QVariantMap {
            {"source", "invalid"}
        } << QString("source must be a mapping");
        QTest::newRow("source-null") << QVariantMap {
            {"source", QVariant {}}
        } << QString("source must be a mapping");
        QTest::newRow("parameters-list") << QVariantMap {
            {"parameters",
             QVariantList {1}}
        } << QString("parameters must be a mapping");
        for (const auto& field : QStringList {"code", "className", "python", "file", "digest"})
        {
            QTest::newRow(qPrintable(field + "-number")) << QVariantMap {
                {"source", QVariantMap {{field, 42}}}
            } << QString("source." + field + " must be a string");
        }
        QTest::newRow("description-string") << QVariantMap {
            {"source",
             QVariantMap {{"description",
                           "invalid"}}}
        } << QString("source.description must be a mapping");
        QTest::newRow("empty-code") << QVariantMap {
            {"source",
             QVariantMap {
                 {"code", ""}}}
        } << QString("source.code must contain");
        QTest::newRow("oversized-code") << QVariantMap {
            {"source",
             QVariantMap {
                 {"code",
                  QString(2 * 1024 * 1024 + 1,
                          'x')}}}
        } << QString("source.code must contain");
    }

    void inlineMalformedConfiguration()
    {
        QFETCH(QVariantMap, configuration);
        QFETCH(QString, reason);
        Fixture    fixture;
        const auto prepared = fixture.registry.prepare("native.python-code", configuration, {}, &fixture.error);
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(!processor, "Malformed explicit inline configuration must not become the identity template");
        QVERIFY2(fixture.error.contains(reason), qPrintable(fixture.error));
    }

    void inlineUnknownOuterConfigurationPreserved()
    {
        Fixture    fixture;
        const auto prepared = fixture.registry.prepare("native.python-code",
                                                       {
                                                           {"extension", QVariantMap {{"retained", 7}}}
        },
                                                       {},
                                                       &fixture.error);
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        QCOMPARE(processor->configuration().value("extension").toMap().value("retained").toInt(), 7);
        const auto result = invoke(*processor, QByteArray("\0", 1));
        QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
        QCOMPARE(result->joined(), QByteArray("\0", 1));
    }

    void inlineNativeChildrenRejectedExplicitly()
    {
        Fixture    fixture;
        const auto checked = fixture.definition(source("return data", "    child = Node('native.bypass')\n"));
        QVERIFY2(!checked.isEmpty(), qPrintable(fixture.error));
        const auto prepared = fixture.registry.prepare("native.python-code",
                                                       Codeflow::inlineConfiguration(checked),
                                                       {},
                                                       &fixture.error);
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY(!processor);
        QVERIFY2(fixture.error.contains("does not support declared Node children"), qPrintable(fixture.error));
    }

    void initTestCase()
    {
        QVERIFY2(!Codeflow::defaultPython().isEmpty(), "A selected CPython interpreter is required");
        QVERIFY2(QFile::exists(Codeflow::hostScript()), qPrintable(Codeflow::hostScript()));
    }

    void inheritedTypedMetadataAndConditions()
    {
        const auto code = QString::fromUtf8(R"PY(
from pathlib import Path
from enum import Enum
from termaster import *
class Mode(Enum):
    FIXED = 'fixed'
    VARIABLE = 'variable'
class Base(Processor):
    enabled = Property(bool, default=True)
    mode = Property(Mode, default=Mode.FIXED)
    path = Property(Path, default='packets.bin', mode='save')
    incoming = Input()
    outgoing = Output()
    @handles(incoming, output=outgoing)
    def process(self, data): return data
class Codeflow(Base):
    width = Property(int, default=2, minimum=1, maximum=8, when=Base.mode.is_('fixed'))
    ratio = Property(float, default=1.5)
)PY");
        QString    error;
        const auto description = Codeflow::inspect(
            {
                {"code", code}
        },
            &error);
        QVERIFY2(!description.isEmpty(), qPrintable(error));
        QCOMPARE(description.value("className").toString(), QString("Codeflow"));
        const auto defaults = description.value("defaults").toMap();
        QCOMPARE(defaults.value("enabled").toBool(), true);
        QCOMPARE(defaults.value("mode").toString(), QString("fixed"));
        QCOMPARE(defaults.value("width").toInt(), 2);
        QCOMPARE(defaults.value("ratio").toDouble(), 1.5);
        const auto schema = description.value("schema").toMap();
        QCOMPARE(schema.value("oneOf").toList().size(), 2);
        QCOMPARE(schema.value("properties").toMap().value("path").toMap().value("x-widget").toString(),
                 QString("filePath"));
    }

    void binaryPacketsManualEmissionAndStateIsolation()
    {
        Fixture    fixture;
        const auto prepared = fixture.prepare(
            source("self.count = getattr(self, 'count', 0) + 1\n        return [b'', data, bytes([self.count])]"));
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto first  = fixture.instantiate(prepared);
        const auto second = fixture.instantiate(prepared);
        QVERIFY2(first && second, qPrintable(fixture.error));
        auto result = invoke(*first, QByteArray("A\0\xff", 3));
        QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
        QCOMPARE(result->outputs.size(), 3);
        QCOMPARE(result->outputs[0].bytes, QByteArray());
        QCOMPARE(result->outputs[1].bytes, QByteArray("A\0\xff", 3));
        QCOMPARE(result->outputs[2].bytes, QByteArray(1, char(1)));
        result = invoke(*first, {});
        QCOMPARE(result->outputs[2].bytes, QByteArray(1, char(2)));
        result = invoke(*second, {});
        QCOMPARE(result->outputs[2].bytes, QByteArray(1, char(1)));

        Fixture    explicitFixture;
        const auto explicitPrepared = explicitFixture.prepare(source("self.outgoing(data)\n        return None"));
        QVERIFY2(explicitPrepared, qPrintable(explicitFixture.error));
        const auto explicitProcessor = explicitFixture.instantiate(explicitPrepared);
        QVERIFY2(explicitProcessor, qPrintable(explicitFixture.error));
        result = invoke(*explicitProcessor, {});
        QVERIFY2(result->error.isEmpty(), qPrintable(result->error));
        QCOMPARE(result->outputs.size(), 1);
        QVERIFY(result->outputs[0].bytes.isEmpty());
    }

    void pairedRxTxRouting()
    {
        Fixture    fixture;
        const auto code     = QString::fromUtf8(R"PY(
from termaster import *
class Codeflow(Processor):
    tx = Input(flow='tx')
    txout = Output(flow='tx')
    rx = Input(flow='rx')
    rxout = Output(flow='rx')
    @handles(tx, output=txout)
    def send(self, data): return b'tx:' + data
    @handles(rx, output=rxout)
    def receive(self, data): return b'rx:' + data
)PY");
        const auto prepared = fixture.prepare(code);
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        const auto rx = invoke(*processor, QByteArray("\0", 1), 0);
        const auto tx = invoke(*processor, {}, 1);
        QVERIFY2(rx->error.isEmpty() && tx->error.isEmpty(), qPrintable(rx->error + tx->error));
        QCOMPARE(rx->joined(), QByteArray("rx:\0", 4));
        QCOMPARE(tx->joined(), QByteArray("tx:"));
        QCOMPARE(rx->outputs.first().port, 0);
        QCOMPARE(tx->outputs.first().port, 1);
    }

    void independentHostsAndSharedCompositionHost()
    {
        Fixture    fixture;
        const auto code     = source("return data + str(os.getpid()).encode() + b'|'", {}, "import os");
        const auto prepared = fixture.prepare(code);
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto first  = fixture.instantiate(prepared);
        const auto second = fixture.instantiate(prepared);
        QVERIFY2(first && second, qPrintable(fixture.error));
        const auto firstPid  = invoke(*first, {})->joined().split('|').first().toLongLong();
        const auto secondPid = invoke(*second, {})->joined().split('|').first().toLongLong();
        QVERIFY(firstPid > 0 && secondPid > 0);
        QVERIFY(firstPid != secondPid);

        Fixture    composition;
        const auto script = composition.definition(code);
        QVERIFY2(!script.isEmpty(), qPrintable(composition.error));
        const QVariantList nodes {
            QVariantMap { {"name", "first"}, {"type", "script"}},
            QVariantMap {{"name", "second"}, {"type", "script"}}
        };
        const QVariantMap graph {
            {    "id",                        "graph"},
            {  "name",                        "Graph"},
            {  "kind",                     "lineflow"},
            {"source", QVariantMap {{"nodes", nodes}}}
        };
        QVERIFY2(composition.publish({
                     {"script", script},
                     { "graph",  graph}
        }),
                 qPrintable(composition.error));
        const auto graphPrepared = composition.registry.prepare("graph", {}, {}, &composition.error);
        QVERIFY2(graphPrepared, qPrintable(composition.error));
        const auto runtime = composition.instantiate(graphPrepared);
        QVERIFY2(runtime, qPrintable(composition.error));
        const auto result = invoke(*runtime, {});
        QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
        const auto pids = result->joined().split('|');
        QCOMPARE(pids.size(), 3);
        QCOMPARE(pids[0], pids[1]);
        QVERIFY(pids[0].toLongLong() > 0);
    }

    void nativeChildRpcAndAsyncStartupTimer()
    {
        Fixture fixture;
        const auto
            code = source("encoded = await self.hex.process(data)\n        return self.seed + b''.join(encoded)",
                          "    pace = Node('native.pacer', byteDelayMs=20)\n"
                          "    hex = Node('native.hex-encoder', separator='')\n"
                          "    async def start(self):\n        self.seed = b''.join(await self.pace.process(b'ab'))\n");
        const auto prepared = fixture.prepare(code);
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        const auto result = invoke(*processor, QByteArray("\0\xab", 2));
        QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
        QCOMPARE(result->joined(), QByteArray("ab00AB"));
    }

    void nativeChildRetriesTransientBackpressure()
    {
        Fixture                fixture;
        const auto             attempts = std::make_shared<std::atomic_int>(0);
        ProcessorCatalog::Type type;
        type.id    = "test.busy-once";
        type.title = "Synthetic transient backpressure";
        type.settingsSchema
            = "version: 1\ntype: termaster.settings-schema\ndescription: Synthetic backpressure\ncontent:\n  type: object\n  properties: {}\n";
        type.create = [attempts](const QVariantMap&, const Processor::Limits&, QString*) {
            return std::make_unique<BusyOnceProcessor>(attempts);
        };
        fixture.registry.registerType("test", std::move(type));
        const auto prepared = fixture.prepare(
            source("return await self.child.process(data)", "    child = Node('test.busy-once')\n"));
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        const QByteArray packet("A\0\xff", 3);
        const auto       result = invoke(*processor, packet);
        QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
        QCOMPARE(result->joined(), packet);
        QCOMPARE(attempts->load(), 2);
    }

    void nestedCodeflowRetriesUntilChildStartupCompletes()
    {
        Fixture    fixture;
        const auto child  = fixture.definition(source("return b'child:' + data",
                                                      "    async def start(self):\n        await asyncio.sleep(0.15)\n",
                                                      "import asyncio"),
                                               "slow-child");
        const auto parent = fixture.definition(
            source("return self.seed + data",
                   "    child = Node('slow-child')\n"
                   "    async def start(self):\n        self.seed = b''.join(await self.child.process(b'\\x00'))\n"),
            "parent");
        QVERIFY2(!child.isEmpty() && !parent.isEmpty(), qPrintable(fixture.error));
        QVERIFY2(fixture.publish({
                     {"slow-child",  child},
                     {    "parent", parent}
        }),
                 qPrintable(fixture.error));
        const auto prepared = fixture.registry.prepare("parent", {}, {}, &fixture.error);
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        const auto result = invoke(*processor, QByteArray("\xff", 1));
        QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
        QCOMPARE(result->joined(), QByteArray("child:\0\xff", 8));
    }

    void stdoutContaminationCannotAlterFrames()
    {
        Fixture    fixture;
        const auto prepared = fixture.prepare(source(
            "print('packet diagnostic')\n        os.write(1, b'native packet diagnostic')\n        return data",
            {},
            "import os, sys, zlib, sqlite3\nprint('import diagnostic')\nos.write(1, b'native import diagnostic')\nassert sys.stdin.read() == ''"));
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        const auto result = invoke(*processor, QByteArray("\0x", 2));
        QVERIFY2(result->completed && result->error.isEmpty(), qPrintable(result->error));
        QCOMPARE(result->joined(), QByteArray("\0x", 2));
    }

    void executionDeadlines_data()
    {
        QTest::addColumn<QString>("body");
        QTest::newRow("python-loop") << QString("while True: pass");
        QTest::newRow("blocked-native-call") << QString("time.sleep(60)\n        return data");
    }

    void executionDeadlines()
    {
        QFETCH(QString, body);
        Fixture    fixture;
        const auto prepared = fixture.prepare(source(body,
                                                     {
        },
                                                     "import time"),
                                              {{"timeoutMs", 150}});
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        QElapsedTimer timer;
        timer.start();
        const auto result = invoke(*processor, {});
        QVERIFY(result->completed);
        QVERIFY(!result->error.isEmpty());
        QVERIFY2(timer.elapsed() < 5000, "The independent host watchdog must bound blocked Python/native calls");
    }

    void cancellationReapsHostAndOwnedChildren()
    {
        Fixture fixture;
        QString declarations;
        QString body = "return str(os.getpid()).encode()";
#ifdef Q_OS_WIN
        declarations
            = "    def start(self):\n        self.child = subprocess.Popen([sys.executable, '-c', 'import time; time.sleep(60)'])\n";
        body += " + b'|' + str(self.child.pid).encode()";
#endif
        const auto prepared = fixture.prepare(source(body, declarations, "import os, subprocess, sys"));
        QVERIFY2(prepared, qPrintable(fixture.error));
        const auto processor = fixture.instantiate(prepared);
        QVERIFY2(processor, qPrintable(fixture.error));
        const auto result = invoke(*processor, {});
        QVERIFY2(result->error.isEmpty(), qPrintable(result->error));
        const auto ids = result->joined().split('|');
        QVERIFY(!ids.isEmpty());
        QList<qint64> pids;
        for (const auto& id : ids)
        {
            const auto pid = id.toLongLong();
            QVERIFY(pid > 0);
            QVERIFY(alive(pid));
            pids.append(pid);
        }
        auto stopped = std::make_shared<bool>(false);
        processor->cancel([stopped] { *stopped = true; });
        QVERIFY(waitUntil([stopped] { return *stopped; }));
        for (const auto pid : pids)
        {
            QVERIFY2(waitUntil([pid] { return !alive(pid); }),
                     qPrintable(QString("Process %1 survived cancellation").arg(pid)));
        }
    }

    void snapshotMissingFileAndPublishedDigestChange()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto file = directory.filePath("missing.py");
        QString    error;
        const auto description = Codeflow::inspect(
            {
                {"code", source()},
                {"file",     file}
        },
            &error);
        QVERIFY2(!description.isEmpty(), qPrintable(error));

        QFile script(file);
        QVERIFY(script.open(QIODevice::WriteOnly));
        const auto code = source();
        QCOMPARE(script.write(code.toUtf8()), code.toUtf8().size());
        script.close();
        Fixture    fixture;
        const auto prepared = fixture.prepare(code,
                                              {
                                                  {"file", file}
        });
        QVERIFY2(prepared, qPrintable(fixture.error));
        QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(script.write("raise RuntimeError('changed source')\n") > 0);
        script.close();
        const auto processor = fixture.instantiate(prepared);
        if (!processor)
        {
            QVERIFY2(fixture.error.contains("changed", Qt::CaseInsensitive), qPrintable(fixture.error));
            return;
        }
        const auto result = invoke(*processor, {});
        QVERIFY2(!result->error.isEmpty(), "Changed published source must fail before execution");
    }

    void metadataPublicationDoesNotImportPython()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        Fixture fixture;
        auto    definition = fixture.definition(source());
        QVERIFY2(!definition.isEmpty(), qPrintable(fixture.error));
        const auto marker        = directory.filePath("imported.txt");
        const auto markerLiteral = QString::fromUtf8("r'%1'").arg(QString(marker).replace("'", "\\'"));
        auto       stored        = definition.value("source").toMap();
        stored.insert("code",
                      "from pathlib import Path\nPath(" + markerLiteral + ").write_text('imported')\n" + source());
        definition.insert("source", stored);
        QVERIFY2(fixture.publish({
                     {"script", definition}
        }),
                 qPrintable(fixture.error));
        QVERIFY(!QFile::exists(marker));
        const auto properties = fixture.registry.properties("script", {}, {}, &fixture.error);
        QVERIFY2(properties, qPrintable(fixture.error));
        QVERIFY(!QFile::exists(marker));
        const auto prepared = fixture.registry.prepare("script", {}, {}, &fixture.error);
        QVERIFY2(prepared, qPrintable(fixture.error));
        QVERIFY(!QFile::exists(marker));
        QString error;
        QVERIFY2(!Codeflow::inspect(stored, &error).isEmpty(), qPrintable(error));
        QVERIFY(QFile::exists(marker));
    }
};

QTEST_GUILESS_MAIN(CodeflowTests)
#include "CodeflowTests.moc"
