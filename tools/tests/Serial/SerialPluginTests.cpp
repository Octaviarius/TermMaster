#include "../Plugin/TransportRegistrationChecks.h"
#include "SerialByteDevice.h"
#include "SerialPlugin.h"

#include <QComboBox>
#include <QLineEdit>
#include <QSerialPortInfo>
#include <QTest>
#include <QWidget>
#include <stdexcept>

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
    int                          started        = 0;
    bool                         canCreate      = false;
    int                          created        = 0;
    int                          cleared        = 0;
    QVariantMap                  configuration;
    QVariantMap                  workspaceSettings() const override
    {
        return configuration;
    }
    void showMessage(const QString&) override
    {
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
    }
    void clearSelectedTerminal() override
    {
        ++cleared;
    }
    void showSelectedTerminalSettings() override
    {
    }
    void refreshTerminalActions() override
    {
        if (failRegistration == "refresh")
        {
            throw std::runtime_error("Synthetic refresh failure");
        }
    }
};
class SerialPluginTests final : public QObject
{
    Q_OBJECT
private slots:
    void everyRegistrationCanRecover()
    {
        checkTransportRegistration<SerialPlugin, FakeHost>();
    }

    void lifecycleAndRetainedRegistrations()
    {
        FakeHost     host;
        SerialPlugin plugin;
        plugin.setHost(&host);
        QVERIFY(plugin.startup());
        QCOMPARE(plugin.state(), Plugin::State::Running);
        QCOMPARE(host.type.id, "serial");
        QCOMPARE(host.type.plugin, "SerialTerminal");
        QVERIFY(host.type.settingsSchema.contains("x-widget: serialPortSelector"));
        QCOMPARE(host.actions.size(), 1);
        QCOMPARE(host.editors.size(), 2);
        auto device = host.type.createDevice();
        QCOMPARE(device->state(), SerialDevice::State::Closed);
        device.reset();
        QVERIFY(!host.type.createPanel);
        host.removalAllowed = false;
        QString error;
        QVERIFY(!plugin.shutdown(&error));
        QCOMPARE(plugin.state(), Plugin::State::Failed);
        QCOMPARE(error, "Synthetic persistence failure");
        QCOMPARE(host.actions.size(), 1);
        QCOMPARE(host.editors.size(), 2);
        QVERIFY(!plugin.startup());
        host.removalAllowed = true;
        host.events.clear();
        QVERIFY(plugin.shutdown());
        QCOMPARE(host.events.first(), "terminal");
        QCOMPARE(host.events.last(), "editor");
        QVERIFY(host.actions.isEmpty());
        QVERIFY(host.editors.isEmpty());
        QVERIFY(plugin.startup());
        QVERIFY(plugin.shutdown());
    }
    void registrationFailuresReleaseOnlyOwnedEntries()
    {
        for (const auto& failure : {QString("editor"), QString("type"), QString("Serial.New")})
        {
            FakeHost host;
            host.failRegistration = failure;
            PluginHost::Action existing;
            existing.id    = "Serial.New";
            existing.title = "Existing command";
            host.actions.insert(existing.id, existing);
            SerialPlugin plugin;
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
    void baudRateSuggestionsAndManualInput()
    {
        FakeHost host;
        host.configuration = {
            {"serial", QVariantMap {{"baudRates", QVariantList {115200, 123456, 123456, 250000}}}}
        };
        SerialPlugin plugin;
        plugin.setHost(&host);
        QVERIFY(plugin.startup());
        const auto factory = host.editors.value("serialBaudRateSelector");
        auto       editor  = factory({}, nullptr);
        auto*      combo   = editor->widget()->findChild<QComboBox*>("baudRateSelector");
        QVERIFY(combo);
        QVERIFY(combo->isEditable());
        QList<int> rates;
        for (int i = 0; i < combo->count(); ++i)
        {
            rates.append(combo->itemData(i).toInt());
        }
        for (const auto rate : QSerialPortInfo::standardBaudRates())
        {
            QVERIFY(rates.contains(rate));
        }
        QCOMPARE(rates.count(123456), 1);
        QCOMPARE(rates.count(115200), 1);
        QVERIFY(rates.contains(250000));
        int changes = 0;
        editor->setChangedCallback([&] { ++changes; });
        editor->setValue(115200);
        QCOMPARE(changes, 0);
        QCOMPARE(editor->value().toInt(), 115200);
        combo->setCurrentIndex(combo->findData(123456));
        QCOMPARE(editor->value().toInt(), 123456);
        QVERIFY(changes > 0);
        combo->setEditText("234567");
        QCOMPARE(editor->value().toInt(), 234567);
        QVERIFY(editor->inputError().isEmpty());
        for (const auto& text :
             {QString(), QString("0"), QString("-1"), QString("2147483648"), QString("1.5"), QString("abc")})
        {
            combo->setEditText(text);
            QVERIFY(!editor->inputError().isEmpty());
        }
        editor->setValue(765432);
        QCOMPARE(combo->currentText(), "765432");
        QCOMPARE(editor->value().toInt(), 765432);
        QVERIFY(editor->inputError().isEmpty());
        host.configuration = {
            {"serial", QVariantMap {{"baudRates", QVariantList {654321}}}}
        };
        auto  next      = factory({}, nullptr);
        auto* nextCombo = next->widget()->findChild<QComboBox*>();
        QVERIFY(nextCombo->findData(654321) >= 0);
        QCOMPARE(nextCombo->findData(123456), -1);
        editor.reset();
        next.reset();
        QVERIFY(plugin.shutdown());
    }
    void creationRevalidatesSession()
    {
        FakeHost     host;
        SerialPlugin plugin;
        plugin.setHost(&host);
        QVERIFY(plugin.startup());
        const auto create = host.actions.value("Serial.New");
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
QTEST_MAIN(SerialPluginTests)
#include "SerialPluginTests.moc"
