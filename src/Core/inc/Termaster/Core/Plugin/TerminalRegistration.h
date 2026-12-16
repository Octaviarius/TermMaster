#pragma once

#include <Termaster/Core/Plugin/PluginHost.h>
#include <exception>
#include <stdexcept>
#include <utility>

/** One transport's GUI-thread registrations. The plugin explicitly clears them while the host
 * is alive. A refused removal keeps the remaining callbacks and module loaded for a retry.
 */
class TerminalRegistration final
{
public:
    TerminalRegistration() = default;
    Q_DISABLE_COPY_MOVE(TerminalRegistration)

    bool empty() const
    {
        return _type.isEmpty() && _actions.isEmpty() && _editors.isEmpty();
    }

    void addEditor(PluginHost& host, const QString& id, PluginHost::EditorFactory factory)
    {
        _record(_editors, id, [&] { host.registerEditor(id, std::move(factory)); });
    }

    void addType(PluginHost& host, PluginHost::TerminalType type)
    {
        if (!_type.isEmpty() || type.id.isEmpty())
        {
            throw std::logic_error("Expected one terminal type per registration");
        }
        auto id = type.id;
        host.registerTerminalType(std::move(type));
        _type = std::move(id);
    }

    void addAction(PluginHost& host, PluginHost::Action action)
    {
        _record(_actions, action.id, [&] { host.registerAction(std::move(action)); });
    }

    bool clear(PluginHost& host, QString* error)
    {
        try
        {
            if (!_type.isEmpty() && !host.unregisterTerminalType(_type, error))
            {
                return false;
            }
            _type.clear();
            while (!_actions.isEmpty())
            {
                host.unregisterAction(_actions.last());
                _actions.removeLast();
            }
            while (!_editors.isEmpty())
            {
                host.unregisterEditor(_editors.last());
                _editors.removeLast();
            }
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
                *error = QString::fromLatin1("Terminal registration removal failed");
            }
        }
        return false;
    }

private:
    QString     _type;
    QStringList _actions;
    QStringList _editors;

    template <typename Register>
    static void _record(QStringList& registered, const QString& id, Register registerItem)
    {
        registered.append(id);
        try
        {
            registerItem();
        }
        catch (...)
        {
            registered.removeLast();
            throw;
        }
    }
};
