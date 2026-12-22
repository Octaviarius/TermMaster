#pragma once

#include <QByteArray>
#include <QIcon>
#include <QKeySequence>
#include <QObject>
#include <QString>
#include <QVariant>
#include <Termaster/Core/Processing/ProcessorCatalog.h>
#include <Termaster/Core/Terminal/SerialDevice.h>
#include <functional>
#include <memory>
#include <stdexcept>

class QWidget;

/** Pure virtual host ABI: plugins link Qt and the SDK, never a second static Core.
 * All methods execute on the GUI thread. Host outlives plugin shutdown.
 */
class PluginHost
{
public:
    enum class SettingsWidget
    {
        Editor,
        Preview,
        Page
    };

    class FieldEditor
    {
    public:
        virtual ~FieldEditor()                                              = default;
        virtual QWidget* widget()                                           = 0;
        virtual QVariant value() const                                      = 0;
        virtual void     setValue(const QVariant& value)                    = 0;
        virtual void     setChangedCallback(std::function<void()> callback) = 0;
        virtual QString  inputError() const
        {
            return {};
        }
    };
    using EditorFactory = std::function<std::unique_ptr<FieldEditor>(const QVariantMap&, QWidget*)>;
    struct TerminalType
    {
        QString id;
        QString title;
        QString plugin;
        /** Optional pure presentation callback over effective settings; no I/O or event processing. */
        std::function<QString(const QVariantMap&)> tabTitle;
        QByteArray                                 settingsSchema;
        QByteArray                                 workspaceSettingsSchema;
        /** Runs on the terminal transport worker. The returned device and all of its resources
         * must belong to that thread; the host joins it before releasing the factory/provider.
         */
        std::function<std::unique_ptr<SerialDevice>()> createDevice;
        /** Optional plugin-owned panel; reparents and owns the supplied common display. */
        std::function<QWidget*(QWidget*, const QVariantMap&, QWidget*)> createPanel;
    };
    struct Action
    {
        /** Semantic placement shared by terminal menus and toolbars. */
        enum class Role
        {
            Additional,
            Create,
            Connect,
            Disconnect,
            Restart,
            Close,
            Clear,
            Settings
        };

        Role role = Role::Additional;
        /** Owning terminal type; filters tab menus without hiding global menu commands. */
        QString terminalType;
        QString id;
        QString title;
        QIcon   icon;
        /** Optional bundled icon name, resolved and owned by the host on registration. */
        QString               iconName;
        QKeySequence          shortcut;
        QString               group;
        std::function<void()> trigger;
        std::function<bool()> enabled;
        std::function<bool()> visible;
    };

    /** Manager assigns the catalog and owner only while invoking plugin lifecycle calls.
     * Factories are registered during startup and automatically removed before unload.
     */
    void setProcessorCatalog(ProcessorCatalog* catalog, QString owner = {})
    {
        _processorCatalog = catalog;
        _processorOwner   = std::move(owner);
    }
    void registerProcessorProvider(const QString& id, ProcessorCatalog::Provider provider)
    {
        if (!_processorCatalog || _processorOwner.isEmpty())
        {
            throw std::logic_error("Processor registration is only available during plugin lifecycle callbacks");
        }
        _processorCatalog->registerProvider(_processorOwner, id, std::move(provider));
    }
    bool unregisterProcessorProvider(const QString& id, QString* error = nullptr)
    {
        if (!_processorCatalog || _processorOwner.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("Processor catalog is unavailable");
            }
            return false;
        }
        return _processorCatalog->unregisterProvider(_processorOwner, id, error);
    }

    void registerProcessorType(ProcessorCatalog::Type type)
    {
        if (!_processorCatalog || _processorOwner.isEmpty())
        {
            throw std::logic_error("Processor registration requires plugin startup scope");
        }

        _processorCatalog->registerType(_processorOwner, std::move(type));
    }

    bool unregisterProcessorType(const QString& id, QString* error = nullptr)
    {
        if (!_processorCatalog || _processorOwner.isEmpty())
        {
            if (error)
            {
                *error = "Processor removal requires plugin lifecycle scope";
            }
            return false;
        }
        return _processorCatalog->unregisterType(_processorOwner, id, error);
    }

    /** Field editors use a scalar value. Root previews and page bodies receive a path-to-value map. */
    void registerSettingsWidget(const QString& id, SettingsWidget kind, EditorFactory factory)
    {
        if (!_settingsWidget)
        {
            throw std::logic_error("Settings widgets require plugin startup");
        }
        _settingsWidget(id, kind, std::move(factory));
    }

    void registerSettingsIcon(const QString& name, const QIcon& icon)
    {
        if (!_settingsIcon)
        {
            throw std::logic_error("Settings icons require plugin startup");
        }
        _settingsIcon(name, icon);
    }

    /** Startup-only. Binding is a relative node below this plugin in each eligible scope. */
    void registerSettingsSchema(const QByteArray& descriptor, const QString& binding = {})
    {
        if (!_settingsSchema)
        {
            throw std::logic_error("Settings registration requires plugin startup");
        }
        _settingsSchema(descriptor, binding);
    }

    void registerSettingsLayout(const QByteArray& descriptor)
    {
        if (!_settingsLayout)
        {
            throw std::logic_error("Layout registration requires plugin startup");
        }
        _settingsLayout(descriptor);
    }

    /** Request default placement during startup, after registering each command. */
    void contribute(const QString& target, const QString& group, const QString& id)
    {
        contribute(target, group, QStringList {id});
    }
    void contribute(const QString& target, const QString& group, const QStringList& ids)
    {
        if (_processorOwner.isEmpty())
        {
            throw std::logic_error("Contribution requires plugin startup");
        }
        _contributions[_processorOwner].append(_placeActions(_processorOwner, target, group, ids));
    }
    void revokeContributions(const QString& owner)
    {
        _contributions.remove(owner);
    }
    virtual ~PluginHost()                                                                       = default;
    /** Snapshot of effective workspace settings; no borrowed storage crosses the plugin ABI. */
    virtual QVariantMap workspaceSettings() const                                               = 0;
    virtual void        showMessage(const QString& message)                                     = 0;
    virtual QObject*    context()                                                               = 0;
    virtual void        registerTerminalType(TerminalType type)                                 = 0;
    /** Closes dependent terminals and settings views before removing their factories. */
    virtual bool          unregisterTerminalType(const QString& type, QString* error = nullptr) = 0;
    virtual void          registerAction(Action action)                                         = 0;
    virtual void          unregisterAction(const QString& id)                                   = 0;
    virtual void          registerEditor(const QString& id, EditorFactory factory)              = 0;
    virtual void          unregisterEditor(const QString& id)                                   = 0;
    virtual void          showCreateTerminal(const QString& type)                               = 0;
    virtual SerialDevice* selectedDevice(const QString& type)                                   = 0;
    virtual bool          canCreateTerminal() const                                             = 0;
    /** User intent remains true while a selected terminal waits for reconnection. */
    virtual bool connectionRequested(const QString& type) const                                 = 0;
    virtual bool hasSelectedTerminal(const QString& type) const                                 = 0;
    virtual void connectSelectedTerminal()                                                      = 0;
    virtual void disconnectSelectedTerminal()                                                   = 0;
    virtual void closeSelectedTerminal()                                                        = 0;
    virtual void clearSelectedTerminal()                                                        = 0;
    virtual void showSelectedTerminalSettings()                                                 = 0;
    virtual void refreshTerminalActions()                                                       = 0;

protected:
    QString registrationOwner() const
    {
        return _processorOwner;
    }
    virtual std::shared_ptr<void> _placeActions(const QString&, const QString&, const QString&, const QStringList&)
    {
        throw std::logic_error("Action layouts unavailable");
    }

private:
    QMap<QString, QList<std::shared_ptr<void>>> _contributions;
    ProcessorCatalog*                           _processorCatalog = nullptr;
    QString                                     _processorOwner;
    friend class PluginManager;
    std::function<void(const QString&, const QIcon&)>                  _settingsIcon;
    std::function<void(const QString&, SettingsWidget, EditorFactory)> _settingsWidget;
    std::function<void(const QByteArray&)>                             _settingsLayout;
    std::function<void(const QByteArray&, const QString&)>             _settingsSchema;
};
