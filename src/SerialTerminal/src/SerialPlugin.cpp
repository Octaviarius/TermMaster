#include "SerialPlugin.h"

#include "Gui/Serial/BaudRateSelector.h"
#include "Gui/Serial/PortSelector.h"

#include <QFile>
#include <Termaster/SerialTerminal/SerialTerminal.h>
#include <exception>

void SerialPlugin::setHost(PluginHost* host)
{
    if (_state == State::Stopped)
    {
        _host = host;
    }
}
bool SerialPlugin::startup(QString* error)
{
    if (_state == State::Running)
    {
        return true;
    }
    if (!_registration.empty())
    {
        if (error)
        {
            *error = "Serial plugin shutdown is incomplete.";
        }
        return false;
    }
    if (!_host)
    {
        if (error)
        {
            *error = "Serial plugin requires an application host.";
        }
        _state = State::Failed;
        return false;
    }
    _state = State::Starting;
    QFile schema(":/SerialTerminal/Settings.yaml");
    QFile workspaceSchema(":/SerialTerminal/WorkspaceSettings.yaml");
    if (!schema.open(QIODevice::ReadOnly) || !workspaceSchema.open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = !schema.isOpen() ? schema.errorString() : workspaceSchema.errorString();
        }
        _state = State::Failed;
        return false;
    }
    try
    {
        _registration
            .addEditor(*_host,
                       "serialPortSelector",
                       [icons = std::make_shared<PortModel::Icons>()](const QVariantMap& options, QWidget* parent) {
                           return std::make_unique<PortSelector>(options, parent, PortSelector::Inventory {}, icons);
                       });

        _registration.addEditor(*_host, "serialBaudRateSelector", [this](const QVariantMap&, QWidget* parent) {
            const auto rates = _host->workspaceSettings().value("serial").toMap().value("baudRates");
            return std::make_unique<BaudRateSelector>(rates, parent);
        });

        PluginHost::TerminalType type;
        type.id                      = "serial";
        type.title                   = "Serial port";
        type.plugin                  = "SerialTerminal";
        type.tabTitle                = [](const QVariantMap&) { return QStringLiteral("Serial"); };
        type.settingsSchema          = schema.readAll();
        type.workspaceSettingsSchema = workspaceSchema.readAll();
        type.createDevice            = createSerialDevice;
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
            *error = "Serial plugin registration failed." + (cleanupError.isEmpty() ? QString() : " " + cleanupError);
        }
        return false;
    }
    return true;
}
bool SerialPlugin::shutdown(QString* error)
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
Plugin::Info SerialPlugin::info() const
{
    return {"SerialTerminal", "COM ports", "1.0.0", {}};
}
Plugin::State SerialPlugin::state() const
{
    return _state;
}
void SerialPlugin::_registerActions()
{
    PluginHost::Action action;
    action.terminalType = "serial";
    action.id           = "Serial.New";
    action.title        = QStringLiteral("New serial terminal...");
    action.iconName     = "cable";
    action.group        = "create";
    action.role         = PluginHost::Action::Role::Create;
    action.shortcut     = QKeySequence("Ctrl+Shift+N, Ctrl+Shift+S");
    action.visible      = [this] { return _host != nullptr; };
    action.enabled      = [this] { return _host && _state == State::Running && _host->canCreateTerminal(); };
    action.trigger      = [this] {
        if (_host && _state == State::Running && _host->canCreateTerminal())
        {
            _host->showCreateTerminal("serial");
        }
    };
    _registration.addAction(*_host, std::move(action));
}
