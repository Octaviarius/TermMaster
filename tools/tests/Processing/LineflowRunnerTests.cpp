#include <QTest>
#include <Termaster/Core/Processing/Lineflow/BoundedFrameBuffer.h>
#include <Termaster/Core/Processing/Lineflow/PacketRunner.h>

namespace lf = termaster::lineflow;
using namespace std::chrono_literals;
namespace
{
class Pair final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Pair>& node)
    {
        node.id("fixture.duplex").name("Duplex");
        node.input("receive", &Pair::receive).flow(lf::Flow::Rx).returns(&Pair::_rx);
        node.input("transmit", &Pair::transmit).flow(lf::Flow::Tx).returns(&Pair::_tx);
        node.output("rx", &Pair::_rx).flow(lf::Flow::Rx);
        node.output("tx", &Pair::_tx).flow(lf::Flow::Tx);
    }

private:
    lf::Output _rx;
    lf::Output _tx;

    lf::Task<QByteArray> receive(QByteArray data)
    {
        co_await lf::sleep(10ms);
        co_return data;
    }
    QByteArray transmit(QByteArray data)
    {
        return data;
    }
};

class Frames final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Frames>& node)
    {
        node.id("fixture.frames").name("Frames");
        node.input("receive", &Frames::receive).returns(&Frames::_out);
        node.output("out", &Frames::_out);
    }

private:
    lf::Output             _out;
    lf::BoundedFrameBuffer _buffer {16, 3, QByteArray("\r\n")};
    QList<QByteArray>      receive(QByteArray data)
    {
        return _buffer.feed(data);
    }
};

class Parent final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Parent>& node)
    {
        node.id("fixture.parent").name("Parent");
        node.input("receive", &Parent::receive).returns(&Parent::_out);
        node.output("out", &Parent::_out);
        node.child("framer", &Parent::_framer, "fixture.frames");
    }

private:
    lf::Output _out;
    lf::Node   _framer;

    lf::Task<QList<QByteArray>> receive(QByteArray data)
    {
        co_return co_await _framer.process(data);
    }
};
} // namespace
class LineflowRunnerTests final : public QObject
{
    Q_OBJECT
private slots:
    void frames()
    {
        lf::BoundedFrameBuffer buffer(8, 2, QByteArray("\r\n"));
        QVERIFY(buffer.feed("a\r").isEmpty());
        QCOMPARE(buffer.feed("\nb\r\n"), (QList<QByteArray> {"a\r\n", "b\r\n"}));
        QVERIFY(buffer.feed("pending").isEmpty());
        QVERIFY_EXCEPTION_THROWN(buffer.feed("xx"), std::length_error);
        QVERIFY_EXCEPTION_THROWN(buffer.feed("\r\n\r\n\r\n"), std::length_error);
        QCOMPARE(buffer.feed("c\r\n"), (QList<QByteArray> {"c\r\n"}));
        lf::BoundedFrameBuffer binary(8, 3, std::nullopt);
        QVERIFY(binary.feed("\x02z").isEmpty());
        QCOMPARE(binary.feed(QByteArray("y\0", 2)), (QList<QByteArray> {"zy", ""}));
    }

    void child()
    {
        lf::Registry registry;
        registry.add<Frames>();
        lf::PacketRunner<Parent> runner(
            {
        },
            {},
            {{"framer", registry.types().first().create}});
        runner.drain();
        QVERIFY(runner.ready());
        runner.inject("a\r");
        runner.drain();
        QVERIFY(runner.take().isEmpty());
        runner.inject("\nb\r\n");
        runner.drain();
        const auto frames = runner.take();
        QCOMPARE(frames.size(), 2);
        QCOMPARE(frames.first().bytes, "a\r\n");
        QCOMPARE(frames.last().bytes, "b\r\n");
        QVERIFY(runner.errors().isEmpty());
    }

    void duplex()
    {
        lf::PacketRunner<Pair> runner;
        runner.drain();
        QVERIFY(runner.ready());
        QCOMPARE(runner.inject("rx"), ::Processor::AcceptResult::Accepted);
        QCOMPARE(runner.inject("tx", 1), ::Processor::AcceptResult::Accepted);
        runner.drain();
        const auto first = runner.take();
        QCOMPARE(first.size(), 1);
        QCOMPARE(first.first().port, 1);
        QCOMPARE(first.first().bytes, "tx");
        runner.advance(9ms);
        QVERIFY(runner.take().isEmpty());
        runner.setCapacity(0);
        runner.advance(1ms);
        QVERIFY(runner.take().isEmpty());
        runner.setCapacity(1);
        runner.drain();
        const auto next = runner.take();
        QCOMPARE(next.size(), 1);
        QCOMPARE(next.first().port, 0);
        QCOMPARE(next.first().bytes, "rx");
        QVERIFY(runner.errors().isEmpty());
        runner.close();
    }
};
QTEST_GUILESS_MAIN(LineflowRunnerTests)
#include "LineflowRunnerTests.moc"
