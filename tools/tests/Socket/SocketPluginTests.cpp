#include "../Plugin/TransportRegistrationChecks.h"
#include "SocketPlugin.h"

#include <QTest>
#include <QWidget>
#include <stdexcept>
#include <utility>

class FakeHost final : public QObject, public PluginHost
{
public:
    QMap<QString, Action>        actions;
    QMap<QString, EditorFactory> editors;
    TerminalType                 type;
    QStringList                  events;
    QString                      failRegistration;
    bool                         removalAllowed = true;
    bool                         selected       = false;
    SerialDevice*                device         = nullptr;
    bool                         wanted         = false;
    int                          stopped        = 0;
    bool                         canCreate      = false;
    int                          created        = 0;
    int                          cleared        = 0;
    int                          closed         = 0;
    int                          settings       = 0;
    QVariantMap                  configuration;
    int                          started = 0;
    QStringList                  messages;
    QVariantMap                  workspaceSettings() const override
    {
        return configuration;
    }
    void showMessage(const QString& message) override
    {
        messages.append(message);
    }
    QObject* context() override
    {
        return this;
    }
    void registerTerminalType(TerminalType value) override
    {
        if (failRegistration == "type")
        {
            throw std::runtime_error("Synthetic type collision");
        }
        type = std::move(value);
    }
    bool unregisterTerminalType(const QString&, QString* error) override
    {
        events.append("terminal");
        if (!removalAllowed)
        {
            if (error)
            {
                *error = "Synthetic persistence failure";
            }
            return false;
        }
        type = {};
        return true;
    }
    void registerAction(Action value) override
    {
        if (actions.contains(value.id) || failRegistration == value.id)
        {
            throw std::runtime_error("Synthetic action collision");
        }
        actions.insert(value.id, std::move(value));
    }
    void unregisterAction(const QString& id) override
    {
        events.append("action");
        actions.remove(id);
    }
    void registerEditor(const QString& id, EditorFactory value) override
    {
        if (editors.contains(id) || failRegistration == "editor" || failRegistration == id)
        {
            throw std::runtime_error("Synthetic editor collision");
        }
        editors.insert(id, std::move(value));
    }
    void unregisterEditor(const QString& id) override
    {
        events.append("editor");
        editors.remove(id);
    }
    void showCreateTerminal(const QString&) override
    {
        ++created;
    }
    SerialDevice* selectedDevice(const QString&) override
    {
        return device;
    }
    bool canCreateTerminal() const override
    {
        return canCreate;
    }
    bool connectionRequested(const QString&) const override
    {
        return wanted;
    }
    bool hasSelectedTerminal(const QString&) const override
    {
        return selected;
    }
    void connectSelectedTerminal() override
    {
        ++started;
        events.append("connect");
    }
    void disconnectSelectedTerminal() override
    {
        ++stopped;
        events.append("disconnect");
    }
    void closeSelectedTerminal() override
    {
        ++closed;
    }
    void clearSelectedTerminal() override
    {
        ++cleared;
    }
    void showSelectedTerminalSettings() override
    {
        ++settings;
    }
    void refreshTerminalActions() override
    {
        if (failRegistration == "refresh")
        {
            throw std::runtime_error("Synthetic refresh failure");
        }
    }
};

class SocketPluginTests final : public QObject
{
    Q_OBJECT
private slots:
    void everyRegistrationCanRecover()
    {
        checkTransportRegistration<SocketPlugin, FakeHost>();
    }

    void lifecycleRetainsFactoriesUntilTypeRemoval()
    {
        FakeHost     host;
        SocketPlugin plugin;
        plugin.setHost(&host);
        QString error;
        QVERIFY2(plugin.startup(&error), qPrintable(error));
        QCOMPARE(plugin.state(), Plugin::State::Running);
        QCOMPARE(host.type.id, "socket");
        QCOMPARE(host.type.plugin, "SocketTerminal");
        QCOMPARE(host.type.title, "Socket");
        QVERIFY(plugin.startup());
        QVERIFY(host.type.settingsSchema.contains("enum: [TCP, UDP]"));
        QVERIFY(host.type.settingsSchema.contains("x-scopes: [session, terminal]"));
        QVERIFY(!host.type.createPanel);
        QCOMPARE(host.actions.size(), 1);
        QVERIFY(host.editors.isEmpty());
        auto device = host.type.createDevice();
        QCOMPARE(device->state(), SerialDevice::State::Closed);
        QVERIFY(device->autoReconnect());
        device.reset();
        host.removalAllowed = false;
        QVERIFY(!plugin.shutdown(&error));
        QCOMPARE(plugin.state(), Plugin::State::Failed);
        QCOMPARE(error, "Synthetic persistence failure");
        QCOMPARE(host.actions.size(), 1);
        QVERIFY(host.editors.isEmpty());
        QVERIFY(!plugin.startup());
        host.removalAllowed = true;
        host.events.clear();
        QVERIFY(plugin.shutdown());
        QCOMPARE(host.events.first(), "terminal");
        QCOMPARE(host.events.last(), "action");
        QVERIFY(host.actions.isEmpty());
        QVERIFY(host.editors.isEmpty());
        QVERIFY(plugin.startup());
        QVERIFY(plugin.shutdown());
    }

    void registrationFailureRollsBackOnlyOwnedContributions()
    {
        for (const auto& failure : {QString("type"), QString("Socket.New")})
        {
            FakeHost host;
            host.failRegistration = failure;
            PluginHost::Action existing;
            existing.id    = "Socket.New";
            existing.title = "Existing command";
            host.actions.insert(existing.id, existing);
            SocketPlugin plugin;
            plugin.setHost(&host);
            QString error;
            QVERIFY(!plugin.startup(&error));
            QVERIFY(!error.isEmpty());
            QVERIFY(host.editors.isEmpty());
            QVERIFY(host.type.id.isEmpty());
            QCOMPARE(host.actions.size(), 1);
            QCOMPARE(host.actions.value(existing.id).title, "Existing command");
            QVERIFY(plugin.shutdown());
            QCOMPARE(host.actions.size(), 1);
        }
    }

    void creationRevalidatesSession()
    {
        FakeHost     host;
        SocketPlugin plugin;
        plugin.setHost(&host);
        QVERIFY(plugin.startup());
        const auto create = host.actions.value("Socket.New");
        QVERIFY(create.visible());
        QVERIFY(!create.enabled());
        create.trigger();
        QCOMPARE(host.created, 0);
        host.canCreate = true;
        QVERIFY(create.enabled());
        create.trigger();
        QCOMPARE(host.created, 1);
        QVERIFY(plugin.shutdown());
        QVERIFY(!create.enabled());
        create.trigger();
        QCOMPARE(host.created, 1);
    }
};
QTEST_MAIN(SocketPluginTests)
#include "SocketPluginTests.moc"
