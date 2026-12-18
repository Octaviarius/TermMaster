#include "NodePluginInfo.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <Termaster/Core/Plugin/HostedPlugin.h>
#include <Termaster/Core/Plugin/Plugin.h>
#include <Termaster/Core/Plugin/PluginHost.h>
#include <Termaster/Lineflow.h>
#include <exception>

namespace lf = termaster::lineflow;
void registerNodes(lf::Registry& registry);

class NodePlugin final : public QObject, public Plugin, public HostedPlugin
{
    Q_OBJECT
    Q_PROPERTY(QString termasterDocumentationRoot MEMBER _documentationRoot)
    Q_PLUGIN_METADATA(IID "org.octaviarius.Termaster.Plugin/1.0" FILE "NodePlugin.json")
    Q_INTERFACES(Plugin HostedPlugin)
public:
    void setHost(PluginHost* host) override
    {
        if (_state == State::Stopped)
        {
            _host = host;
        }
    }
    bool startup(QString* error = nullptr) override
    {
        if (_state == State::Running)
        {
            return true;
        }
        if (!_host || !_types.isEmpty())
        {
            if (error)
            {
                *error = "Node plugin requires a host and completed shutdown";
            }
            return false;
        }
        _state = State::Starting;
        try
        {
            lf::Registry registry({}, _documentationRoot);
            registerNodes(registry);
            auto types = registry.types();
            // Every descriptor has been finalized before any host publication.
            for (auto& type : types)
            {
                const auto id = type.id;
                _host->registerProcessorType(std::move(type));
                _types.append(id);
            }
            _state = State::Running;
            return true;
        }
        catch (const std::exception& exception)
        {
            if (error)
            {
                *error = QString::fromUtf8(exception.what());
            }
        }
        catch (...)
        {
            if (error)
            {
                *error = "Node plugin registration failed";
            }
        }
        // The plugin manager rolls back all owner publications on startup failure.
        _state = State::Failed;
        return false;
    }
    bool shutdown(QString* error = nullptr) override
    {
        _state = State::Stopping;
        while (!_types.isEmpty())
        {
            if (!_host || !_host->unregisterProcessorType(_types.last(), error))
            {
                _state = State::Failed;
                return false;
            }
            _types.removeLast();
        }
        _state = State::Stopped;
        return true;
    }
    Info info() const override
    {
        const auto metadata = QJsonDocument::fromJson(QByteArray::fromHex(TERMASTER_NODE_INFO_HEX)).object();
        return {metadata.value("id").toString(),
                metadata.value("name").toString(),
                metadata.value("version").toString(),
                {}};
    }
    State state() const override
    {
        return _state;
    }

private:
    PluginHost* _host  = nullptr;
    State       _state = State::Stopped;
    QStringList _types;
    QString     _documentationRoot;
};
#include "NodePlugin.moc"
