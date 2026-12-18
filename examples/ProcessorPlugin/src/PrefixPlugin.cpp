#include "PrefixPlugin.h"

#include "PrefixProcessor.h"

#include <QThread>
#include <Termaster/Core/Plugin/PluginHost.h>
#include <exception>

void PrefixPlugin::setHost(PluginHost* host)
{
    _host = host;
}

bool PrefixPlugin::startup(QString* error)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (_registered)
    {
        return true;
    }
    _state = State::Starting;

    if (!_host)
    {
        if (error)
        {
            *error = "Prefix example needs a host";
        }
        _state = State::Failed;
        return false;
    }

    try
    {
        termaster::lineflow::Registry registry;
        registry.add<PrefixProcessor>();
        _host->registerProcessorType(registry.types().first());
        _registered = true;
        _state      = State::Running;
        return true;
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
}

bool PrefixPlugin::shutdown(QString* error)
{
    Q_ASSERT(QThread::currentThread() == thread());
    _state = State::Stopping;
    if (_registered && (!_host || !_host->unregisterProcessorType("sample.prefix", error)))
    {
        // Retain registration and the host when prepared factories or instances pin code.
        _state = State::Failed;
        return false;
    }

    _registered = false;
    _state      = State::Stopped;
    return true;
}

Plugin::Info PrefixPlugin::info() const
{
    return {"ProcessorTutorialPlugin", "Prefix processor tutorial", "1.0.0", {}};
}

Plugin::State PrefixPlugin::state() const
{
    return _state;
}
