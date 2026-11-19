#include "PythonPlugin.h"

#include "Codeflow.h"
#include "Embedded/EmbeddedService.h"

#include <exception>
void PythonPlugin::setHost(PluginHost* host)
{
    if (_state == State::Stopped)
    {
        _host = host;
    }
}
bool PythonPlugin::startup(QString* error)
{
    if (_state == State::Running)
    {
        return true;
    }
    if (!_host || _provider || !_types.isEmpty())
    {
        if (error)
        {
            *error = "Python plugin requires a host and a fully stopped lifecycle";
        }
        return false;
    }
    _state = State::Starting;
    try
    {
        _runtime = std::make_shared<EmbeddedService>();
        _host->registerProcessorProvider("codeflow", Codeflow::provider(_runtime));
        _provider = true;
        for (int channels : {1, 2})
        {
            auto       type = Codeflow::inlineType(channels, _runtime);
            const auto id   = type.id;
            _host->registerProcessorType(std::move(type));
            _types.append(id);
        }
    }
    catch (const std::exception& exception)
    {
        if (error)
        {
            *error = QString::fromUtf8(exception.what());
        }
        _state = State::Failed;
        return false;
    }
    _state = State::Running;
    return true;
}
bool PythonPlugin::shutdown(QString* error)
{
    _state = State::Stopping;
    while (!_types.isEmpty())
    {
        if (!_host->unregisterProcessorType(_types.last(), error))
        {
            return false;
        }
        _types.removeLast();
    }
    if (_provider)
    {
        if (!_host->unregisterProcessorProvider("codeflow", error))
        {
            return false;
        }
        _provider = false;
    }
    _runtime.reset();
    _state = State::Stopped;
    return true;
}
Plugin::Info PythonPlugin::info() const
{
    return {"PythonProcessor", "Python processors", "1.0.0", {}};
}
Plugin::State PythonPlugin::state() const
{
    return _state;
}
