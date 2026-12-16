#pragma once
#include <QObject>
#include <QPointer>
#include <Termaster/Core/Plugin/HostedPlugin.h>
#include <Termaster/Core/Plugin/Plugin.h>
#include <Termaster/Core/Plugin/PluginHost.h>
#include <Termaster/Core/Plugin/TerminalRegistration.h>

class EnvironmentEditor;

class ConsolePlugin final : public QObject, public Plugin, public HostedPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.octaviarius.Termaster.Plugin/1.0" FILE "ConsolePlugin.json")
    Q_INTERFACES(Plugin HostedPlugin)
public:
    void  setHost(PluginHost* host) override;
    bool  startup(QString* error = nullptr) override;
    bool  shutdown(QString* error = nullptr) override;
    Info  info() const override;
    State state() const override;

private:
    PluginHost*                        _host  = nullptr;
    State                              _state = State::Stopped;
    TerminalRegistration               _registration;
    QList<QPointer<EnvironmentEditor>> _editors;
    void                               _registerActions();
    bool                               _refreshEnvironment(bool restart);
    bool                               _actionEnabled(const QString& id) const;
};
