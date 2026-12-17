#include <QFile>
#include <Termaster/Core/Plugin/HostedPlugin.h>
#include <Termaster/Core/Plugin/Plugin.h>
#include <Termaster/Core/Plugin/PluginHost.h>

class MonitoringPlugin final : public QObject, public Plugin, public HostedPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.octaviarius.Termaster.Plugin/1.0" FILE "MonitoringPlugin.json")
    Q_INTERFACES(Plugin HostedPlugin)

public:
    void setHost(PluginHost* host) override
    {
        _host = host;
    }
    Info info() const override
    {
        return {"acme.monitor", "Settings example", "1.0.0", {}};
    }
    State state() const override
    {
        return _state;
    }

    bool startup(QString* error) override
    {
        if (!_host)
        {
            if (error)
            {
                *error = "The settings example requires a plugin host";
            }
            return false;
        }
        _host->registerSettingsLayout(_read("Layout"));
        for (const auto* name : {"Display", "Monitoring", "Diagnostics"})
        {
            _host->registerSettingsSchema(_read(name));
        }
        _state = State::Running;
        return true;
    }

    bool shutdown(QString*) override
    {
        _state = State::Stopped;
        return true;
    }

private:
    PluginHost* _host  = nullptr;
    State       _state = State::Stopped;

    static QByteArray _read(const QString& name)
    {
        QFile file(":/acme/monitor/" + name + ".yaml");
        if (!file.open(QIODevice::ReadOnly))
        {
            throw std::runtime_error("Missing monitoring descriptor");
        }
        return file.readAll();
    }
};

#include "MonitoringPlugin.moc"
