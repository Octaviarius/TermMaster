#include "Vectors.h"

#include <Termaster/Core/Plugin/HostedPlugin.h>
#include <Termaster/Core/Plugin/Plugin.h>
#include <Termaster/Core/Plugin/PluginHost.h>
#include <Termaster/Core/Processing/Lineflow/BoundedFrameBuffer.h>
#include <Termaster/Lineflow.h>
#include <algorithm>
#include <exception>
#include <stdexcept>

template <int Kind>
class Example final : public termaster::lineflow::Processor
{
public:
    static void describe(termaster::lineflow::NodeType<Example>& node)
    {
        using termaster::lineflow::Flow;
        node.id("examples." + vectorNames()[Kind].toLower()).name(vectorNames()[Kind]).group("Packet examples");
        node.input("incoming", &Example::_receive).title("Input1").flow(Flow::Rx).returns(&Example::_output);
        node.output("outgoing", &Example::_output).title("Output1").flow(Flow::Rx);
        if constexpr (Kind == 8)
        {
            node.input("transmit", &Example::_transmit).title("Input2").flow(Flow::Tx).returns(&Example::_txOutput);
            node.output("wire", &Example::_txOutput).title("Output2").flow(Flow::Tx);
        }
        if constexpr (Kind == 7)
        {
            node.property("prefix", &Example::_prefix).defaultValue("P:").maxLength(256);
        }
        if constexpr (Kind == 6)
        {
            node.property("check", &Example::_check).defaultValue(false);
        }
        node.configure([](Example& object, QVariantMap&, const ::Processor::Limits& limits) {
            object._bytes  = std::min<qsizetype>(limits.maxBytes, 65536);
            object._chunks = std::min<qsizetype>(limits.maxChunks, 1024);
            object.ctx().setInputLimit(object._bytes);
            if constexpr (Kind == 4 || Kind == 5)
            {
                object._frames.emplace(object._bytes,
                                       object._chunks,
                                       Kind == 4 ? std::optional<QByteArray> {"\n"} : std::nullopt);
            }
        });
    }

private:
    qsizetype                                              _bytes  = 65536;
    qsizetype                                              _chunks = 1024;
    QString                                                _prefix;
    bool                                                   _check = false;
    termaster::lineflow::Output                            _output;
    termaster::lineflow::Output                            _txOutput;
    std::optional<termaster::lineflow::BoundedFrameBuffer> _frames;

    QList<QByteArray> _receive(QByteArray data)
    {
        if (data.size() > _bytes)
        {
            throw std::length_error("packet byte limit exceeded");
        }
        QList<QByteArray> outputs;
        if constexpr (Kind == 0)
        {
            outputs.append(data);
        }
        if constexpr (Kind == 1 || Kind == 8)
        {
            outputs.append(data.toUpper());
        }
        if constexpr (Kind == 2)
        {
            outputs.append(data.replace("ab", "XY"));
        }
        if constexpr (Kind == 3)
        {
            if (!data.startsWith('#'))
            {
                outputs.append(data);
            }
        }
        if constexpr (Kind == 4 || Kind == 5)
        {
            try
            {
                outputs = _frames->feed(data);
            }
            catch (const std::length_error& error)
            {
                auto message = QString::fromUtf8(error.what());
                if (!message.isEmpty())
                {
                    message[0] = message[0].toLower();
                }
                throw std::length_error(message.toStdString());
            }
        }
        if constexpr (Kind == 6)
        {
            unsigned char sum   = 0;
            const auto    count = data.size() - (_check ? 1 : 0);
            for (qsizetype index = 0; index < count; ++index)
            {
                sum += static_cast<unsigned char>(data[index]);
            }
            if (_check)
            {
                if (data.isEmpty() || sum != static_cast<unsigned char>(data.back()))
                {
                    throw std::runtime_error("checksum mismatch");
                }
                data.chop(1);
            }
            else
            {
                data.append(char(sum));
            }
            outputs.append(data);
        }
        if constexpr (Kind == 7)
        {
            outputs.append(_prefix.toUtf8() + data);
        }
        if constexpr (Kind == 9)
        {
            if (data.startsWith('!'))
            {
                ctx().log("invalid packet");
                throw std::runtime_error("invalid packet");
            }
            outputs.append(data);
        }
        qsizetype bytes = 0;
        for (const auto& packet : outputs)
        {
            bytes += packet.size();
        }
        if (bytes > _bytes || outputs.size() > _chunks)
        {
            throw std::length_error("packet output limit exceeded");
        }
        return outputs;
    }
    QByteArray _transmit(QByteArray data)
    {
        if (data.size() > _bytes)
        {
            throw std::length_error("packet byte limit exceeded");
        }
        return data.toLower();
    }
};

class VectorPlugin final : public QObject, public Plugin, public HostedPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.octaviarius.Termaster.Plugin/1.0" FILE "VectorPlugin.json")
    Q_INTERFACES(Plugin HostedPlugin)

public:
    Info info() const override
    {
        return {"VectorPlugin", "Packet examples", "1.0.0", {}};
    }
    State state() const override
    {
        return _state;
    }
    void setHost(PluginHost* host) override
    {
        _host = host;
    }

    bool startup(QString* error) override
    {
        if (!_host || !_ids.isEmpty())
        {
            return _state == State::Running;
        }
        _state = State::Starting;
        try
        {
            termaster::lineflow::Registry nodes;
            nodes.add<Example<0>>();
            nodes.add<Example<1>>();
            nodes.add<Example<2>>();
            nodes.add<Example<3>>();
            nodes.add<Example<4>>();
            nodes.add<Example<5>>();
            nodes.add<Example<6>>();
            nodes.add<Example<7>>();
            nodes.add<Example<8>>();
            nodes.add<Example<9>>();
            for (auto type : nodes.types())
            {
                const auto id = type.id;
                _host->registerProcessorType(std::move(type));
                _ids.append(id);
            }
            _state = State::Running;
            return true;
        }
        catch (const std::exception& e)
        {
            if (error)
            {
                *error = QString::fromUtf8(e.what());
            }
            shutdown(nullptr);
            _state = State::Failed;
            return false;
        }
    }

    bool shutdown(QString* error) override
    {
        while (!_ids.isEmpty())
        {
            if (!_host || !_host->unregisterProcessorType(_ids.last(), error))
            {
                _state = State::Failed;
                return false;
            }
            _ids.removeLast();
        }
        _state = State::Stopped;
        return true;
    }

private:
    PluginHost* _host  = nullptr;
    State       _state = State::Stopped;
    QStringList _ids;
};

#include "VectorPlugin.moc"
