#include "SocketPlugin.h"

#include <QFile>
#include <Termaster/SocketTerminal/SocketTerminal.h>
#include <exception>

void SocketPlugin::setHost(PluginHost* host)
{
    if (_state == State::Stopped)
    {
        _host = host;
    }
}
bool SocketPlugin::startup(QString* error)
{
    if (_state == State::Running)
    {
        return true;
    }
    if (!_registration.empty())
    {
        if (error)
        {
            *error = "Socket plugin shutdown is incomplete.";
        }
        return false;
    }
    if (!_host)
    {
        if (error)
        {
            *error = "Socket plugin requires an application host.";
        }
        _state = State::Failed;
        return false;
    }
    _state = State::Starting;
    QFile schema(":/SocketTerminal/Settings.yaml");
    if (!schema.open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = schema.errorString();
        }
        _state = State::Failed;
        return false;
    }
    try
    {
        PluginHost::TerminalType type;
        type.id       = "socket";
        type.title    = "Socket";
        type.plugin   = "SocketTerminal";
        type.tabTitle = [](const QVariantMap& settings) {
            return settings.value("transport").toMap().value("protocol").toString() == "udp" ? QStringLiteral("UDP") :
                                                                                               QStringLiteral("TCP");
        };
        type.settingsSchema = schema.readAll();
        type.createDevice   = createSocketDevice;
        _registration.addType(*_host, std::move(type));
        _registerActions();
        _state = State::Running;
        _host->refreshTerminalActions();
    }
    catch (const std::exception& exception)
    {
        const auto reason = QString::fromUtf8(exception.what());
        QString    cleanupError;
        shutdown(&cleanupError);
        _state = State::Failed;
        if (error)
        {
            *error = cleanupError.isEmpty() ? reason : reason + "; " + cleanupError;
        }
        return false;
    }
    catch (...)
    {
        QString cleanupError;
        shutdown(&cleanupError);
        _state = State::Failed;
        if (error)
        {
            *error = "Socket plugin registration failed." + (cleanupError.isEmpty() ? QString() : " " + cleanupError);
        }
        return false;
    }
    return true;
}
bool SocketPlugin::shutdown(QString* error)
{
    if (_state == State::Stopped)
    {
        return true;
    }
    _state = State::Stopping;
    if (_host && !_registration.clear(*_host, error))
    {
        _state = State::Failed;
        return false;
    }
    _state = State::Stopped;
    return true;
}
Plugin::Info SocketPlugin::info() const
{
    return {"SocketTerminal", "Socket", "1.0.0", {}};
}
Plugin::State SocketPlugin::state() const
{
    return _state;
}
void SocketPlugin::_registerActions()
{
    PluginHost::Action action;
    action.terminalType = "socket";
    action.id           = "Socket.New";
    action.title        = QStringLiteral("New socket terminal...");
    action.iconName     = "network";
    action.group        = "create";
    action.role         = PluginHost::Action::Role::Create;
    action.shortcut     = QKeySequence("Ctrl+Shift+N, Ctrl+Shift+T");
    action.visible      = [this] { return _host != nullptr; };
    action.enabled      = [this] { return _host && _state == State::Running && _host->canCreateTerminal(); };
    action.trigger      = [this] {
        if (_host && _state == State::Running && _host->canCreateTerminal())
        {
            _host->showCreateTerminal("socket");
        }
    };
    _registration.addAction(*_host, std::move(action));
}
