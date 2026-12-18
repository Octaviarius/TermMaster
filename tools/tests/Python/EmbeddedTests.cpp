#include "../../../src/PythonProcessor/src/Embedded/EmbeddedRuntime.h"

#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

namespace
{
QString script(const QString& body, const QString& extra = {})
{
    return "import asyncio\nfrom termaster import *\nclass Codeflow(Processor):\n" + extra
         + "    incoming = Input()\n    outgoing = Output()\n    @handles(incoming, output=outgoing)\n"
           "    async def process(self, data):\n        "
         + body + "\n";
}

bool wait(const std::function<bool()>& predicate)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 3000)
    {
        if (predicate())
        {
            return true;
        }
        QTest::qWait(1);
    }
    return predicate();
}

struct Result
{
    QList<Processor::Chunk> output;
    QString                 error;
    bool                    done = false;
};

std::shared_ptr<Result> invoke(Processor& processor, const QByteArray& data, int port = 0)
{
    auto                    result   = std::make_shared<Result>();
    Processor::AcceptResult accepted = Processor::AcceptResult::WouldBlock;
    wait([&] {
        accepted = processor.accept({data, port},
                                    {[result](Processor::Chunk output) { result->output.append(std::move(output)); },
                                     [result](QString error) {
                                         result->error = std::move(error);
                                         result->done  = true;
                                     }});
        return accepted != Processor::AcceptResult::WouldBlock;
    });
    if (accepted == Processor::AcceptResult::Accepted)
    {
        wait([result] { return result->done; });
    }
    return result;
}

struct Stop
{
    Processor* processor;
    ~Stop()
    {
        auto done = std::make_shared<bool>(false);
        processor->cancel([done] { *done = true; });
        wait([done] { return *done; });
    }
};
} // namespace

class EmbeddedTests final : public QObject
{
    Q_OBJECT
private:
    EmbeddedRuntime _runtime;

private slots:
    void initTestCase()
    {
        const auto home = qEnvironmentVariable("TERMASTER_EMBEDDED_PYTHON_HOME");
        const auto sdk  = qEnvironmentVariable("TERMASTER_PYTHON_RUNTIME_ROOT");
        const auto host = qEnvironmentVariable("TERMASTER_EMBEDDED_HOST");
        QVERIFY2(!home.isEmpty() && !sdk.isEmpty() && !host.isEmpty(),
                 "Set explicit embedded home, SDK root and shim paths");
        QString error;
        QVERIFY2(_runtime.initialize(home, sdk, host, &error), qPrintable(error));
        QVERIFY(!_runtime.version().isEmpty());
    }

    void binaryTypedStateAndAsyncLifecycle()
    {
        QString    error;
        const auto code = script(
            "await asyncio.sleep(0.001)\n        self.count += 1\n        return [b'', data, bytes([self.count + self.offset])]",
            "    offset = Property(int, default=2, minimum=0, maximum=9)\n"
            "    async def start(self):\n        await asyncio.sleep(0.001)\n        self.count = 0\n"
            "    async def stop(self):\n        await asyncio.sleep(0.001)\n");
        auto processor = EmbeddedRuntime::create(
            {
                {"code", code}
        },
            {{"offset", 3}},
            {},
            &error);
        QVERIFY2(processor, qPrintable(error));
        Stop       stop {processor.get()};
        const auto result = invoke(*processor, QByteArray("\0\xff", 2));
        QVERIFY2(result->done && result->error.isEmpty(), qPrintable(result->error));
        QCOMPARE(result->output.size(), 3);
        QVERIFY(result->output[0].bytes.isEmpty());
        QCOMPARE(result->output[1].bytes, QByteArray("\0\xff", 2));
        QCOMPARE(result->output[2].bytes, QByteArray(1, char(4)));
        QVERIFY(!_runtime.finalize(&error));
        QVERIFY(error.contains("Cancel and destroy"));
    }

    void manualEmitAndNoOutput()
    {
        QString error;
        auto    processor = EmbeddedRuntime::create(
            {
                {"code", script("if data: self.outgoing(data)\n        return None")}
        },
            {},
            {},
            &error);
        QVERIFY2(processor, qPrintable(error));
        Stop       stop {processor.get()};
        const auto empty = invoke(*processor, {});
        QVERIFY(empty->done && empty->error.isEmpty());
        QVERIFY(empty->output.isEmpty());
        const auto binary = invoke(*processor, QByteArray("\0", 1));
        QVERIFY(binary->done && binary->error.isEmpty());
        QCOMPARE(binary->output.size(), 1);
        QCOMPARE(binary->output[0].bytes, QByteArray("\0", 1));
        QCOMPARE(processor->accept({{}, 2}, {}), Processor::AcceptResult::Rejected);
    }

    void exceptionMixedEmissionAndQuota_data()
    {
        QTest::addColumn<QString>("body");
        QTest::newRow("exception") << QString("raise ValueError('fixture error')");
        QTest::newRow("mixed") << QString("self.outgoing(data)\n        return data");
        QTest::newRow("quota") << QString("return [data, data, data]");
        QTest::newRow("text") << QString("return 'invalid'");
    }

    void exceptionMixedEmissionAndQuota()
    {
        QFETCH(QString, body);
        QString           error;
        Processor::Limits limits;
        limits.maxBytes  = 4;
        limits.maxChunks = 2;
        auto processor   = EmbeddedRuntime::create(
            {
                {"code", script(body)}
        },
            {},
            limits,
            &error);
        QVERIFY2(processor, qPrintable(error));
        Stop       stop {processor.get()};
        const auto result = invoke(*processor, "xx");
        QVERIFY(result->done);
        QVERIFY(!result->error.isEmpty());
        QCOMPARE(result->output.size(), body.startsWith("self.outgoing(") ? 1 : 0);
    }

    void pairedPortsAndIndependentInstances()
    {
        const QString code
            = "from termaster import *\nclass Codeflow(Processor):\n"
              " rx=Input(flow='rx')\n tx=Input(flow='tx')\n rxout=Output(flow='rx')\n txout=Output(flow='tx')\n"
              " @handles(rx,output=rxout)\n def receive(self,data):\n  self.count=getattr(self,'count',0)+1\n  return data+bytes([self.count])\n"
              " @handles(tx,output=txout)\n def send(self,data):return data\n";
        QString error;
        auto    first = EmbeddedRuntime::create(
            {
                {"code", code}
        },
            {},
            {},
            &error);
        QVERIFY2(first, qPrintable(error));
        Stop firstStop {first.get()};
        auto second = EmbeddedRuntime::create(
            {
                {"code", code}
        },
            {},
            {},
            &error);
        QVERIFY2(second, qPrintable(error));
        Stop secondStop {second.get()};
        QCOMPARE(first->inputCount(), 2);
        QCOMPARE(first->outputCount(), 2);
        QCOMPARE(invoke(*first, {})->output.first().bytes, QByteArray(1, char(1)));
        QCOMPARE(invoke(*first, {})->output.first().bytes, QByteArray(1, char(2)));
        QCOMPARE(invoke(*second, {})->output.first().bytes, QByteArray(1, char(1)));
        const auto tx = invoke(*first, {}, 1);
        QVERIFY(tx->done && tx->error.isEmpty());
        QCOMPARE(tx->output.size(), 1);
        QCOMPARE(tx->output.first().port, 1);
        QVERIFY(tx->output.first().bytes.isEmpty());
    }

    void cancellationDrainsNativeExecutorBeforeAcknowledgement()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QString    error;
        const auto root = directory.path().replace("'", "\\'");
        const auto extra
            = QString(
                  "    def work(self):\n"
                  "        import time\n        from pathlib import Path\n"
                  "        root = Path(r'%1')\n        (root / 'started').touch()\n"
                  "        deadline = time.monotonic() + 2\n"
                  "        while not (root / 'release').exists() and time.monotonic() < deadline: time.sleep(0.002)\n"
                  "        (root / 'finished').touch()\n")
                  .arg(root);
        auto processor = EmbeddedRuntime::create(
            {
                {"code", script("await asyncio.to_thread(self.work)\n        return data", extra)}
        },
            {},
            {},
            &error);
        QVERIFY2(processor, qPrintable(error));
        Stop stop {processor.get()};
        auto accepted = Processor::AcceptResult::WouldBlock;
        QVERIFY(wait([&] {
            accepted = processor->accept({"packet", 0}, {});
            return accepted != Processor::AcceptResult::WouldBlock;
        }));
        QCOMPARE(accepted, Processor::AcceptResult::Accepted);
        QVERIFY(wait([&] { return QFile::exists(directory.filePath("started")); }));
        auto stopped = std::make_shared<bool>(false);
        processor->cancel([stopped] { *stopped = true; });
        QTest::qWait(20);
        QVERIFY(!*stopped);
        QFile release(directory.filePath("release"));
        QVERIFY(release.open(QIODevice::WriteOnly));
        release.close();
        QVERIFY(wait([stopped] { return *stopped; }));
        QVERIFY(QFile::exists(directory.filePath("finished")));
    }

    void nodeRpcRejectedAndInvalidSource()
    {
        QString error;
        QVERIFY(!EmbeddedRuntime::create(
            {
                {"code", "invalid syntax!"}
        },
            {},
            {},
            &error));
        QVERIFY(error.contains("SyntaxError"));
        QVERIFY(!EmbeddedRuntime::create(
            {
                {"code", script("return data", "    child = Node('native.bypass')\n")}
        },
            {},
            {},
            &error));
        QVERIFY(error.contains("does not support declared Node children"));
    }

    void cleanupTestCase()
    {
        QCOMPARE(_runtime.instanceCount(), 0);
        QString error;
        QVERIFY2(_runtime.finalize(&error), qPrintable(error));
    }
};

QTEST_GUILESS_MAIN(EmbeddedTests)
#include "EmbeddedTests.moc"
