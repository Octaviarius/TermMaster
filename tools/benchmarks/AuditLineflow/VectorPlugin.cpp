#include "Vectors.h"

#include <QJsonDocument>
#include <Termaster/Core/Plugin/HostedPlugin.h>
#include <Termaster/Core/Plugin/Plugin.h>
#include <Termaster/Core/Plugin/PluginHost.h>
#include <Termaster/Core/Processing/SynchronousProcessor.h>
#include <algorithm>
#include <exception>

class Example final : public SynchronousProcessor
{
public:
    Example(int kind, const Limits& limits, QVariantMap configuration) :
        SynchronousProcessor(_bounded(limits)), _kind(kind), _bytes(_bounded(limits).maxBytes),
        _configuration(std::move(configuration)), _prefix(_configuration.value("prefix").toString().toUtf8()),
        _check(_configuration.value("check").toBool())
    {
    }
    QVariantMap configuration() const override
    {
        return _configuration;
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
    int         _kind;
    qsizetype   _bytes;
    QByteArray  _pending;
    QVariantMap _configuration;
    QByteArray  _prefix;
    QString     _diagnostic;
    bool        _check = false;

    static Limits _bounded(Limits limits)
    {
        limits.maxBytes  = std::min<qsizetype>(limits.maxBytes, 65536);
        limits.maxChunks = std::min<qsizetype>(limits.maxChunks, 1024);
        return limits;
    }

    void _reset() noexcept override
    {
        _pending.clear();
    }

    QString _process(Chunk input, Output& outputs) override
    {
        auto    data = std::move(input.bytes);
        QString error;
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
                    const auto offset = start + (_kind == 5 ? 1 : 0);
                    if (!outputs.append(_pending.mid(offset, end - offset)))
                    {
                        _pending.clear();
                        error = QString::fromLatin1("frame count limit exceeded, buffer reset");
                        break;
                    }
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
                outputs.append(input.port == 0 ? data.toUpper() : data.toLower(), input.port);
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
        return error;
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
            const auto names = vectorNames();
            for (int kind = 0; kind < names.size(); ++kind)
            {
                ProcessorCatalog::Type type;
                type.id         = "examples." + names[kind].toLower();
                type.title      = names[kind];
                type.group      = "Packet examples";
                type.inputCount = type.outputCount = kind == 8 ? 2 : 1;
                QVariantMap properties;
                if (kind == 7)
                {
                    properties.insert("prefix",
                                      QVariantMap {
                                          {     "type", "string"},
                                          {  "default",     "P:"},
                                          {"maxLength",      256}
                    });
                }
                if (kind == 6)
                {
                    properties.insert("check",
                                      QVariantMap {
                                          {   "type", "boolean"},
                                          {"default",     false}
                    });
                }
                for (auto it = properties.cbegin(); it != properties.cend(); ++it)
                {
                    type.defaults.insert(it.key(), it.value().toMap().value("default"));
                }
                const QVariantMap document {
                    {    "version",                                                            1},
                    {       "type",                                  "termaster.settings-schema"},
                    {"description",                                             "Packet example"},
                    {    "content", QVariantMap {{"type", "object"}, {"properties", properties}}}
                };
                type.settingsSchema = QJsonDocument::fromVariant(document).toJson(QJsonDocument::Compact);
                type.create         = [kind, properties](const QVariantMap&       config,
                                                         const Processor::Limits& limits,
                                                         QString*                 why) -> std::unique_ptr<Processor> {
                    if (limits.maxBytes < 1 || limits.maxChunks < 1)
                    {
                        if (why)
                        {
                            *why = QString::fromLatin1("Invalid packet example limits");
                        }
                        return {};
                    }
                    QVariantMap resolved = config;
                    for (auto it = properties.cbegin(); it != properties.cend(); ++it)
                    {
                        const auto field    = it.value().toMap();
                        const auto fallback = field.value("default");
                        const auto value    = config.value(it.key(), fallback);
                        if (value.typeId() != fallback.typeId())
                        {
                            if (why)
                            {
                                *why = it.key() + " must be " + field.value("type").toString();
                            }
                            return {};
                        }
                        if (field.contains("maxLength")
                            && value.toString().toUcs4().size() > field.value("maxLength").toInt())
                        {
                            if (why)
                            {
                                *why = it.key() + " exceeds maxLength " + field.value("maxLength").toString();
                            }
                            return {};
                        }
                        resolved.insert(it.key(), value);
                    }
                    return std::make_unique<Example>(kind, limits, std::move(resolved));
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
