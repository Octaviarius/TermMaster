#include <QScopeGuard>
#include <Termaster/Lineflow.h>
#include <chrono>
#include <optional>
#include <stdexcept>
#ifdef LINEFLOW_TEST_PROBE
#include <atomic>
#endif

namespace lf = termaster::lineflow;

#ifdef LINEFLOW_TEST_PROBE
namespace
{
int constructions = 0;
} // namespace

extern "C" Q_DECL_EXPORT int prefixConstructions()
{
    return constructions;
}
#endif

class Prefix final : public lf::Processor
{
    using Self = Prefix;

public:
#ifdef LINEFLOW_TEST_PROBE
    Prefix()
    {
        ++constructions;
    }
#endif

    static void describe(lf::NodeType<Self>& node)
    {
        node.id("example.prefix")
            .name("Add prefix")
            .description("Prepend text to each packet")
            .group("Text")
            .icon("text-prefix")
            .documentationFile("Help/Prefix.md")
            .related({"native.hex-encoder"});

        node.input("incoming", &Self::process).returns(&Self::_outgoing);
        node.output("outgoing", &Self::_outgoing);

        node.property("prefix", &Self::_prefix)
            .title("Prefix")
            .group("Format")
            .defaultValue("RX: ")
            .maxLength(256)
            .description("Text inserted before the payload.")
            .documentation("Use an empty string to pass the payload unchanged.");
    }

private:
    lf::Output _outgoing;
    QString    _prefix;

    QByteArray process(QByteArray data)
    {
        return _prefix.toUtf8() + data;
    }
};

/** One owned producer thread makes one bounded attempt; refusal is observable. */
class Producer final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Producer>& node)
    {
        node.id("example.producer")
            .name("One tick")
            .group("Examples")
            .description("Emit one tick packet from an owned worker thread.")
            .documentation(
                "## Usage\n\nStart to emit one packet. Incoming packets are ignored.\n\n## Example\n\nStartup emits `74 69 63 6B` (tick).\n\n## Limits\n\nNo retries. Output backpressure raises an error; cancellation stops the worker.");
        node.input("incoming", &Producer::process);
        node.output("outgoing", &Producer::_output);
    }
    void start()
    {
        ctx().createThread([this](std::stop_token stop) {
            if (stop.stop_requested())
            {
                return;
            }
            const auto result = _output(QByteArray("tick"));
            if (result.status() == lf::SendStatus::WouldBlock)
            {
                throw std::runtime_error("Tick output has no capacity");
            }
        });
    }

private:
    lf::Output _output;
    void       process(QByteArray)
    {
    }
};

/** Complete frames require an upstream framer; requests are never retransmitted. */
class AckChannel final : public lf::Processor
{
public:
    static void describe(lf::NodeType<AckChannel>& node)
    {
        node.id("example.ack")
            .name("Request and ACK")
            .group("Protocol")
            .description("Send framed requests and wait for matching acknowledgments.")
            .documentation(
                "## Usage\n\nPlace a complete-frame parser upstream. TX prefixes requests; RX consumes ACK frames.\n\n## Example\n\nTX `41 00` sends `52 45 51 3A 41 00`; RX `41 43 4B 3A 41 00` completes it.\n\n## Limits\n\nTwo-second timeout; no retransmission. All ACK-prefixed frames are consumed, including mismatches.");
        node.input("from_device", &AckChannel::receive)
            .title("Device")
            .flow(lf::Flow::Rx)
            .returns(&AckChannel::_terminal);
        node.input("from_terminal", &AckChannel::transmit).title("Terminal").flow(lf::Flow::Tx);
        node.output("to_terminal", &AckChannel::_terminal).title("Terminal").flow(lf::Flow::Rx);
        node.output("to_device", &AckChannel::_device).title("Device").flow(lf::Flow::Tx);
    }

private:
    lf::Output                _terminal;
    lf::Output                _device;
    lf::Event                 _ack;
    std::optional<QByteArray> _expected;

    lf::Task<void> transmit(QByteArray data)
    {
        using namespace std::chrono_literals;
        _ack.clear();
        _expected        = QByteArray("ACK:") + data;
        const auto reset = qScopeGuard([this] { _expected.reset(); });
        co_await _device(QByteArray("REQ:") + data);
        co_await lf::waitFor(_ack.wait(), 2s);
    }
    std::optional<QByteArray> receive(QByteArray data)
    {
        if (!data.startsWith("ACK:"))
        {
            return data;
        }
        if (_expected && data == *_expected)
        {
            _ack.set();
        }
        return std::nullopt;
    }
};

class ChildEncoder final : public lf::Processor
{
public:
    static void describe(lf::NodeType<ChildEncoder>& node)
    {
        node.id("example.child")
            .name("HEX through a child")
            .group("Examples")
            .description("Encode each packet using a declared hexadecimal child.")
            .related({"native.hex-encoder"})
            .documentation(
                "## Usage\n\nThe owned child encodes packets as uppercase hexadecimal without separators.\n\n## Example\n\nInput `41 00` produces ASCII `4100` (`34 31 30 30`).\n\n## Limits\n\nRequires the native.hex-encoder provider. Encoded output uses twice the input bytes and must fit runtime limits.");
        node.input("incoming", &ChildEncoder::process).returns(&ChildEncoder::_output);
        node.output("outgoing", &ChildEncoder::_output);
        node.child("encoder", &ChildEncoder::_encoder, "native.hex-encoder")
            .configuration({
                {"letterCase", "upper"},
                { "separator",      ""}
        });
    }

private:
    lf::Output                  _output;
    lf::Node                    _encoder;
    lf::Task<QList<QByteArray>> process(QByteArray data)
    {
        co_return co_await _encoder.process(std::move(data));
    }
};

#ifdef LINEFLOW_TEST_PROBE
namespace
{
std::atomic<int> suspendedHeartbeats = 0;
} // namespace
extern "C" Q_DECL_EXPORT int heartbeatSuspensions()
{
    return suspendedHeartbeats.load();
}
class Heartbeat final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Heartbeat>& node)
    {
        node.id("example.heartbeat")
            .name("Heartbeat")
            .group("Tests")
            .description("Exercise cancellation of an asynchronous timer callback.")
            .documentation(
                "## Usage\n\nStart the synthetic timer fixture; incoming packets are ignored.\n\n## Example\n\nFirst callback emits `68 65 61 72 74 62 65 61 74` (heartbeat).\n\n## Limits\n\nTest-only. Later callbacks sleep for thirty seconds; cancellation must drain suspended work.");
        node.input("incoming", &Heartbeat::process);
        node.output("outgoing", &Heartbeat::_outgoing);
    }
    void start()
    {
        using namespace std::chrono_literals;
        ctx().timer(5ms, [this] { return heartbeat(); }, true);
    }

private:
    lf::Output _outgoing;
    bool       _sent = false;
    void       process(QByteArray)
    {
    }
    lf::Task<void> heartbeat()
    {
        using namespace std::chrono_literals;
        struct Suspension
        {
            Suspension()
            {
                ++suspendedHeartbeats;
            }
            ~Suspension()
            {
                --suspendedHeartbeats;
            }
        } suspension;
        co_await lf::sleep(_sent ? 30s : 1ms);
        _sent = true;
        _outgoing(QByteArray("heartbeat"));
    }
};
#endif

void registerNodes(lf::Registry& registry)
{
    registry.add<Prefix>();
    registry.add<Producer>();
    registry.add<AckChannel>();
    registry.add<ChildEncoder>();
#ifdef LINEFLOW_TEST_PROBE
    registry.add<Heartbeat>();
    if (qEnvironmentVariableIsSet("LINEFLOW_TEST_DUPLICATE"))
    {
        registry.add<Prefix>();
    }
#endif
}
