#include "Codec.h"

#include "PacketTransform.h"

#include <Termaster/Core/SettingsSchema.h>
#include <Termaster/Lineflow.h>
#include <yaml-cpp/yaml.h>

namespace
{
YAML::Node properties(const QByteArray& fragment)
{
    return fragment.isEmpty() ? YAML::Node(YAML::NodeType::Map) : YAML::Load(fragment.constData());
}
QString prefixed(const QString& prefix, QString key)
{
    if (prefix.isEmpty())
    {
        return key;
    }
    key[0] = key[0].toUpper();
    return prefix + key;
}
void appendProperties(YAML::Node destination, const YAML::Node& fields, const QString& prefix)
{
    for (const auto& field : fields)
    {
        auto descriptor = YAML::Clone(field.second);
        if (!prefix.isEmpty())
        {
            descriptor["x-group"] = prefix.toStdString();
        }
        destination[prefixed(prefix, QString::fromStdString(field.first.as<std::string>())).toStdString()] = descriptor;
    }
}
} // namespace

Codec::Codec(QVariantMap                configuration,
             QString                    wireName,
             QString                    payloadName,
             std::unique_ptr<Processor> inverse,
             std::unique_ptr<Processor> direct) :
    _configuration(std::move(configuration)), _wireName(std::move(wireName)), _payloadName(std::move(payloadName)),
    _codecs {std::move(inverse), std::move(direct)}
{
    QPointer<Codec> guard(this);
    for (int port = 0; port < inputCount(); ++port)
    {
        _codecs[port]->setOutputHandler([guard, port](Chunk output) {
            if (guard && !guard->_stopped && guard->_failure.isEmpty())
            {
                output.port = port;
                guard->publishOutput(std::move(output));
            }
        });
        _codecs[port]->setErrorHandler([guard](QString error) {
            if (guard && !guard->_stopped && guard->_failure.isEmpty())
            {
                guard->_failure = error;
                guard->publishError(std::move(error));
            }
        });
    }
}

QVariantMap Codec::configuration() const
{
    return _configuration;
}
int Codec::inputCount() const
{
    return 2;
}
int Codec::outputCount() const
{
    return 2;
}
QString Codec::inputName(int port) const
{
    if (port < 0 || port >= inputCount())
    {
        return {};
    }
    return (port == 1) ? _payloadName : _wireName;
}
QString Codec::outputName(int port) const
{
    if (port < 0 || port >= outputCount())
    {
        return {};
    }
    return (port == 1) ? _wireName : _payloadName;
}

Processor::AcceptResult Codec::accept(Chunk input, Callbacks callbacks)
{
    if (_stopped || !_failure.isEmpty() || input.port < 0 || input.port >= inputCount())
    {
        return AcceptResult::Rejected;
    }

    const int port = input.port;
    input.port     = 0;
    QPointer<Codec> guard(this);
    auto            output    = std::move(callbacks.output);
    auto            completed = std::move(callbacks.completed);
    return _codecs[port]->accept(std::move(input),
                                 {[guard, port, output = std::move(output)](Chunk chunk) {
                                      if (guard && !guard->_stopped && guard->_failure.isEmpty() && output)
                                      {
                                          chunk.port = port;
                                          output(std::move(chunk));
                                      }
                                  },
                                  [guard, completed = std::move(completed)](QString error) {
                                      if (!guard || guard->_stopped)
                                      {
                                          return;
                                      }
                                      if (!error.isEmpty() && guard->_failure.isEmpty())
                                      {
                                          // Preserve completions already in flight on the peer port.
                                          // Only explicit cancellation suppresses accepted callbacks.
                                          guard->_failure = error;
                                      }
                                      if (completed)
                                      {
                                          completed(guard->_failure.isEmpty() ? std::move(error) : guard->_failure);
                                      }
                                  }});
}

void Codec::cancel(std::function<void()> quiescent)
{
    _stopped = true;
    if (_pendingCancellation == 0)
    {
        if (quiescent)
        {
            quiescent();
        }
        return;
    }
    if (quiescent)
    {
        _quiescent.append(std::move(quiescent));
    }
    if (_pendingCancellation != -1)
    {
        return;
    }

    _pendingCancellation = inputCount();
    QPointer<Codec> guard(this);
    for (int port = 0; port < inputCount(); ++port)
    {
        const auto& codec = _codecs[port];
        codec->setOutputHandler({});
        codec->setErrorHandler({});
        codec->cancel([guard] {
            if (guard)
            {
                guard->_cancelled();
            }
        });
        if (!guard)
        {
            return;
        }
    }
}

void Codec::_cancelled()
{
    if (--_pendingCancellation != 0)
    {
        return;
    }
    auto callbacks = std::move(_quiescent);
    for (auto& callback : callbacks)
    {
        callback();
    }
}

Codec::Definition::Definition(QByteArray commonSchema,
                              QByteArray directProperties,
                              QByteArray inverseProperties,
                              Factory    direct,
                              Factory    inverse,
                              QString    wireName,
                              QString    payloadName,
                              QString    directPrefix,
                              QString    inversePrefix) :
    _commonSchema(std::move(commonSchema)), _directProperties(std::move(directProperties)),
    _inverseProperties(std::move(inverseProperties)), _direct(std::move(direct)), _inverse(std::move(inverse)),
    _wireName(std::move(wireName)), _payloadName(std::move(payloadName)), _directPrefix(std::move(directPrefix)),
    _inversePrefix(std::move(inversePrefix))
{
}

QByteArray Codec::Definition::schema(Mode mode) const
{
    auto document = YAML::Load(_commonSchema.constData());
    auto content  = document["content"];
    if (!content["properties"].IsMap())
    {
        content["properties"] = YAML::Node(YAML::NodeType::Map);
    }
    if (mode != Mode::Inverse)
    {
        appendProperties(content["properties"],
                         properties(_directProperties),
                         mode == Mode::Duplex ? _directPrefix : QString {});
    }
    if (mode != Mode::Direct)
    {
        appendProperties(content["properties"],
                         properties(_inverseProperties),
                         mode == Mode::Duplex ? _inversePrefix : QString {});
    }
    if (mode == Mode::Duplex)
    {
        for (const auto& prefix : {_inversePrefix, _directPrefix})
        {
            if (properties(prefix == _directPrefix ? _directProperties : _inverseProperties).size() == 0)
            {
                continue;
            }
            YAML::Node group;
            group["id"]    = prefix.toStdString();
            auto title     = prefix;
            title[0]       = title[0].toUpper();
            group["title"] = title.toStdString();
            content["x-groups"].push_back(group);
        }
    }
    return QByteArray::fromStdString(YAML::Dump(document));
}

std::unique_ptr<Processor> Codec::Definition::create(Mode                     mode,
                                                     const QVariantMap&       configuration,
                                                     const Processor::Limits& limits,
                                                     QString*                 error) const
{
    auto normalized = configuration;
    auto lanes      = _prepare(mode, normalized, limits, error);
    if (!lanes[0] || mode != Mode::Duplex)
    {
        return std::move(lanes[0]);
    }
    return std::make_unique<Codec>(std::move(normalized),
                                   _wireName,
                                   _payloadName,
                                   std::move(lanes[0]),
                                   std::move(lanes[1]));
}

Codec::Definition::Lanes Codec::Definition::_prepare(Mode                     mode,
                                                     QVariantMap&             configuration,
                                                     const Processor::Limits& limits,
                                                     QString*                 error) const
{
    if (mode != Mode::Duplex)
    {
        auto lane = (mode == Mode::Direct ? _direct : _inverse)(configuration, limits, error);
        if (lane)
        {
            configuration = lane->configuration();
        }
        return {std::move(lane), nullptr};
    }
    auto normalized  = configuration;
    auto instantiate = [&](const Factory& factory, const QByteArray& fragment, const QString& prefix) {
        const auto fields = properties(fragment);
        auto       values = configuration;
        for (const auto& field : fields)
        {
            const auto key = QString::fromStdString(field.first.as<std::string>());
            values.remove(key);
            const auto scoped = prefixed(prefix, key);
            if (configuration.contains(scoped))
            {
                values.insert(key, configuration.value(scoped));
            }
        }
        auto processor = factory(values, limits, error);
        if (processor)
        {
            const auto resolved = processor->configuration();
            for (auto it = resolved.cbegin(); it != resolved.cend(); ++it)
            {
                // Known directional fields are scoped; common fields and unknown configuration stay intact.
                if (fields[it.key().toStdString()])
                {
                    normalized.insert(prefixed(prefix, it.key()), it.value());
                }
                else if (!configuration.contains(it.key()))
                {
                    normalized.insert(it.key(), it.value());
                }
            }
        }
        return processor;
    };
    auto inverse = instantiate(_inverse, _inverseProperties, _inversePrefix);
    if (!inverse)
    {
        return {};
    }
    auto direct = instantiate(_direct, _directProperties, _directPrefix);
    if (!direct)
    {
        return {};
    }
    configuration = SettingsSchema(schema(Mode::Duplex)).activeValues(normalized);
    return {std::move(inverse), std::move(direct)};
}

namespace lf = termaster::lineflow;

/** Bind each direction directly to its stateful byte algorithm. The SDK owns delivery. */
class CodecNode final : public lf::Processor
{
public:
    static void describe(lf::NodeType<CodecNode>&        node,
                         const Codec::Definition&        family,
                         Codec::Mode                     mode,
                         const QString&                  group,
                         const Codec::Definition::Label& label)
    {
        node.id("native." + label.id).name(label.title).group(group).failStop();
        const bool direct = mode == Codec::Mode::Direct;
        node.description(
            QString("%1 conversion between %2 and %3.").arg(label.title, family._payloadName, family._wireName));
        QString     payload;
        QString     encoded;
        QString     settings;
        QString     limitations;
        QStringList related;
        if (label.id.startsWith("hex"))
        {
            payload  = "41 00";
            encoded  = "34 31 20 30 30 (ASCII 41 00)";
            settings = "Default settings";
            limitations
                = "The encoder inserts its literal separator between bytes. Only hexadecimal digits and optionally ASCII whitespace are accepted by the decoder; arbitrary separators are not decoded. With accumulate disabled, an odd digit count fails the packet; enabling it retains an unmatched digit across packets.";
            related = {"native.hex-encoder", "native.hex-decoder", "native.hex-codec"};
        }
        else if (label.id.startsWith("base64"))
        {
            payload  = "41";
            encoded  = "51 51 3D 3D (ASCII QQ==)";
            settings = "Default standard alphabet and padding";
            limitations
                = "Supply a complete Base64 packet. Invalid alphabet characters, misplaced padding and nonzero unused bits fail decoding. requirePadding controls incomplete final groups, not streaming accumulation. Wrapped encoder lines use the configured line ending; decoder whitespace acceptance is independent.";
            related = {"native.base64-encoder", "native.base64-decoder", "native.base64-codec"};
        }
        else if (label.id.startsWith("length"))
        {
            payload  = "41 42";
            encoded  = "02 00 41 42";
            settings = "Default fixed two-byte little-endian prefix, excluding field size with zero adjustment";
            limitations
                = "The length field describes one whole packet, not a byte-stream accumulator. Unwrap rejects a field inconsistent with the supplied packet. Fixed-width overflow, noncanonical or oversized ULEB128 and invalid length arithmetic fail processing. Both peers must agree on field inclusion and adjustment.";
            related = {"native.length-wrap", "native.length-unwrap", "native.length-codec"};
        }
        else if (label.id.startsWith("checksum"))
        {
            payload  = "01 02";
            encoded  = "01 02 03";
            settings = "Set algorithm to sum8 and position to suffix (the default algorithm is crc16-modbus)";
            limitations
                = "Only payload bytes enter the checksum. Supply the entire payload and checksum in one packet. Unwrap rejects a missing or mismatched checksum. A checksum detects accidental corruption and provides no authentication. Custom CRC parameters and byte order must match the peer.";
            related = {"native.checksum-wrap", "native.checksum-unwrap", "native.checksum-codec"};
        }
        else if (label.id.startsWith("stuffing"))
        {
            payload  = "41";
            encoded  = "41 C0";
            settings = "Default suffix boundary and byte replacement settings";
            limitations
                = "Reserved delimiter and escape bytes are replaced by configured byte pairs. Invalid escapes or missing required boundaries fail decoding. With framing disabled supply a complete packet; enabling framing buffers chunks until delimiters and cancellation discards an incomplete frame. This is fixed-pair stuffing, not every SLIP variant.";
            related = {"native.stuffing-wrap", "native.stuffing-unwrap", "native.stuffing-codec"};
        }
        else
        {
            payload  = "41 00";
            encoded  = "78 9C 73 64 00 00 00 84 00 42";
            settings = "Default zlib wrapper and default compression level";
            limitations
                = "Each packet contains a complete independent DEFLATE stream. Wire bytes can vary with compressor versions or settings; the example is one valid zlib stream. Uncompress rejects truncation and trailing junk. Concatenated complete members require explicit acceptance. Expanded output is limited by maxOutputBytes and the host limit. Raw streams require explicit raw format selection.";
            related = {"native.compress", "native.uncompress", "native.compression-codec"};
        }
        related.removeAll("native." + label.id);
        QString usage;
        QString example;
        if (mode == Codec::Mode::Duplex)
        {
            usage = QString(
                        "On Rx, convert %1 to %2. On Tx, convert %2 back to %1. Use matching settings at both ends.")
                        .arg(family._wireName, family._payloadName);
            example
                = QString(
                      "%1. Rx converts `%2` to `%3`. Tx converts `%3` to `%2`. All values are hexadecimal bytes unless explicitly marked ASCII.")
                      .arg(settings, encoded, payload);
        }
        else
        {
            usage = QString("Convert each complete %1 packet to %2. Use matching settings at both ends.")
                        .arg(direct ? family._payloadName : family._wireName,
                             direct ? family._wireName : family._payloadName);
            example
                = QString(
                      "%1. Input `%2` produces output `%3`. All values are hexadecimal bytes unless explicitly marked ASCII.")
                      .arg(settings, direct ? payload : encoded, direct ? encoded : payload);
        }
        node.documentation(
                QString(
                    "## Usage\n\n%1\n\n## Example\n\n%2\n\n## Limitations and failures\n\n%3 Input and output remain bounded by runtime byte limits; a processing error stops this node instance.")
                    .arg(usage, example, limitations))
            .related(related);

        if (mode == Codec::Mode::Duplex)
        {
            node.description(QString("Decodes incoming %1 to %2 and encodes outgoing %2 to %1.")
                                 .arg(family._wireName, family._payloadName));
        }
        node.input("incoming", &CodecNode::_receive)
            .flow(lf::Flow::Rx)
            .title(direct ? family._payloadName : family._wireName)
            .returns(&CodecNode::_rx);
        node.output("outgoing", &CodecNode::_rx)
            .flow(lf::Flow::Rx)
            .title(direct ? family._wireName : family._payloadName);
        if (mode == Codec::Mode::Duplex)
        {
            node.input("transmit", &CodecNode::_send)
                .flow(lf::Flow::Tx)
                .title(family._payloadName)
                .returns(&CodecNode::_tx);
            node.output("wire", &CodecNode::_tx).flow(lf::Flow::Tx).title(family._wireName);
        }
        node.settingsSchema(family.schema(mode),
                            [family, mode](CodecNode& self, QVariantMap& values, const ::Processor::Limits& limits) {
                                QString error;
                                self._lanes = family._prepare(mode, values, limits, &error);
                                if (!self._lanes[0])
                                {
                                    throw std::invalid_argument(error.toStdString());
                                }
                                for (size_t port = 0; port < self._lanes.size(); ++port)
                                {
                                    if (self._lanes[port])
                                    {
                                        self._algorithms[port] = &dynamic_cast<PacketTransform&>(*self._lanes[port]);
                                    }
                                }
                            });
    }

private:
    lf::Output                      _rx;
    lf::Output                      _tx;
    Codec::Definition::Lanes        _lanes;
    std::array<PacketTransform*, 2> _algorithms {};

    QList<QByteArray> _transform(size_t port, QByteArray data)
    {
        QString error;
        auto    output = _algorithms[port]->transform(std::move(data), error);
        if (!error.isEmpty())
        {
            throw std::runtime_error(error.toStdString());
        }
        return output;
    }

    QList<QByteArray> _receive(QByteArray data)
    {
        return _transform(0, std::move(data));
    }
    QList<QByteArray> _send(QByteArray data)
    {
        return _transform(1, std::move(data));
    }
};

void Codec::Definition::addNodes(lf::Registry&  registry,
                                 const QString& group,
                                 Label          direct,
                                 Label          inverse,
                                 Label          duplex) const
{
    registry.add<CodecNode>(*this, Mode::Direct, group, direct);
    registry.add<CodecNode>(*this, Mode::Inverse, group, inverse);
    registry.add<CodecNode>(*this, Mode::Duplex, group, duplex);
}
