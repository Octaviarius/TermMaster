#include "Vectors.h"

#include <Termaster/Core/Plugin/HostedPlugin.h>
#include <Termaster/Core/Plugin/Plugin.h>
#include <Termaster/Core/Plugin/PluginHost.h>
#include <algorithm>
#include <exception>

class Example final : public Processor
{
public:
    Example(int kind, const Limits& limits) :
        _kind(kind), _bytes(std::min<qsizetype>(limits.maxBytes, 65536)),
        _chunks(std::min<qsizetype>(limits.maxChunks, 1024))
    {
    }
    QVariantMap configuration() const override
    {
        return {
            {"prefix", _prefix},
            { "check",  _check}
        };
    }
    int inputCount() const override
    {
        return _kind == 8 ? 2 : 1;
    }
    int outputCount() const override
    {
        return inputCount();
    }
    QString diagnostics() const override
    {
        return _diagnostic;
    }
    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        if (_stopped || input.port < 0 || input.port >= inputCount() || input.bytes.size() > _bytes)
        {
            return AcceptResult::Rejected;
        }
        auto              data = std::move(input.bytes);
        QString           error;
        QList<QByteArray> outputs;
        switch (_kind)
        {
            case 0:
                outputs.append(data);
                break;
            case 1:
                outputs.append(data.toUpper());
                break;
            case 2:
                outputs.append(data.replace("ab", "XY"));
                break;
            case 3:
                if (!data.startsWith('#'))
                {
                    outputs.append(data);
                }
                break;
            case 4:
            case 5:
            {
                if (data.size() > _bytes - _pending.size())
                {
                    _pending.clear();
                    error = QString::fromLatin1("frame byte limit exceeded, buffer reset");
                    break;
                }
                _pending.append(data.constData(), data.size());
                qsizetype start = 0;
                while (start < _pending.size())
                {
                    const auto end = _kind == 4 ? _pending.indexOf('\n', start) + 1 :
                                                  start + 1 + static_cast<unsigned char>(_pending.at(start));
                    if (!end || end > _pending.size())
                    {
                        break;
                    }
                    if (outputs.size() >= _chunks)
                    {
                        _pending.clear();
                        error = QString::fromLatin1("frame count limit exceeded, buffer reset");
                        break;
                    }
                    const auto offset = start + (_kind == 5 ? 1 : 0);
                    outputs.append(_pending.mid(offset, end - offset));
                    start = end;
                }
                if (error.isEmpty())
                {
                    _pending.remove(0, start);
                }
                break;
            }
            case 6:
            {
                if (_check)
                {
                    if (!verify(data))
                    {
                        error = QString::fromLatin1("checksum mismatch");
                    }
                    else
                    {
                        outputs.append(data.first(data.size() - 1));
                    }
                    break;
                }
                unsigned char sum = 0;
                for (auto byte : data)
                {
                    sum += static_cast<unsigned char>(byte);
                }
                data.append(char(sum));
                outputs.append(data);
                break;
            }
            case 7:
                outputs.append(_prefix + data);
                break;
            case 8:
                outputs.append(input.port == 0 ? data.toUpper() : data.toLower());
                break;
            case 9:
                if (data.startsWith('!'))
                {
                    _diagnostic = QString::fromLatin1("invalid packet");
                    error       = _diagnostic;
                }
                else
                {
                    outputs.append(data);
                }
                break;
        }
        qsizetype remaining = _bytes;
        for (const auto& output : outputs)
        {
            if (output.size() > remaining)
            {
                error = QString::fromLatin1("output limit exceeded");
                break;
            }
            remaining -= output.size();
        }
        if (error.isEmpty())
        {
            for (auto& output : outputs)
            {
                callbacks.output({std::move(output), input.port});
            }
        }
        callbacks.completed(error);
        return AcceptResult::Accepted;
    }
    void cancel(std::function<void()> ready) override
    {
        _stopped = true;
        _pending.clear();
        if (ready)
        {
            ready();
        }
    }
    void setPrefix(QByteArray prefix)
    {
        _prefix = std::move(prefix);
    }
    void setCheck(bool check)
    {
        _check = check;
    }
    static bool verify(const QByteArray& data)
    {
        if (data.isEmpty())
        {
            return false;
        }
        unsigned char sum = 0;
        for (auto byte : data.first(data.size() - 1))
        {
            sum += static_cast<unsigned char>(byte);
        }
        return sum == static_cast<unsigned char>(data.back());
    }

private:
    int        _kind;
    qsizetype  _bytes;
    qsizetype  _chunks;
    QByteArray _pending;
    QByteArray _prefix = "P:";
    QString    _diagnostic;
    bool       _stopped = false;
    bool       _check   = false;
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
            const auto names = vectorNames();
            for (int kind = 0; kind < names.size(); ++kind)
            {
                ProcessorCatalog::Type type;
                type.id         = "examples." + names[kind].toLower();
                type.title      = names[kind];
                type.group      = "Packet examples";
                type.inputCount = type.outputCount = kind == 8 ? 2 : 1;
                type.settingsSchema
                    = "version: 1\ntype: termaster.settings-schema\ndescription: Packet example\ncontent:\n  type: object\n  properties: ";
                type.settingsSchema += kind == 7 ? "{prefix: {type: string, default: 'P:', maxLength: 256}}\n" :
                                       kind == 6 ? "{check: {type: boolean, default: false}}\n" :
                                                   "{}\n";
                type.create          = [kind](const QVariantMap&       config,
                                              const Processor::Limits& limits,
                                              QString*                 why) -> std::unique_ptr<Processor> {
                    const auto prefix = config.value("prefix", "P:");
                    const auto check  = config.value("check", false);
                    if (limits.maxBytes < 1 || limits.maxChunks < 1 || prefix.typeId() != QMetaType::QString
                        || prefix.toString().size() > 256 || check.typeId() != QMetaType::Bool)
                    {
                        if (why)
                        {
                            *why = QString::fromLatin1("Invalid packet example parameters or limits");
                        }
                        return {};
                    }
                    auto instance = std::make_unique<Example>(kind, limits);
                    instance->setPrefix(prefix.toString().toUtf8());
                    instance->setCheck(check.toBool());
                    return instance;
                };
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
