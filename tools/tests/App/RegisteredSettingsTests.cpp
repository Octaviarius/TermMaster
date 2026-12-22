#include "ApplicationElevation.h"
#include "Gui/Processing/ProcessorFavorites.h"
#include "Gui/Settings/ActionLayoutPage.h"
#include "Gui/Settings/FavoritesEditor.h"
#include "Gui/Settings/LineflowSettingsEditor.h"
#include "Gui/Settings/ProcessorFavoritesEditor.h"
#include "Gui/Settings/SettingsDialog.h"
#include "Gui/Settings/SettingsPages.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QToolButton>
#include <QTreeView>
#include <QtTest>
#include <Termaster/Core/ActionLayouts.h>
#include <Termaster/Core/CommandRegistry.h>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <Termaster/Core/Plugin/PluginManager.h>
#include <Termaster/Core/Processing/NativeProcessors.h>
#include <Termaster/Core/Processing/ProcessorRegistry.h>

namespace
{
SettingsRegistry fixture()
{
    SettingsRegistry registry("app");
    registry.registerLayout("app", SettingsLayout(R"(version: 1
type: termaster.settings-layout
description: Shared titles
content:
  categories:
    - {id: first, title: Same, icon: plug}
    - {id: second, title: Same, icon: star}
  windows:
    workspace: {title: Workspace settings, initial: port}
)"));
    registry.registerSchema("serial",
                            std::make_shared<const SettingsSchema>(R"(version: 1
type: termaster.settings-schema
description: Serial
content:
  type: object
  title: Port
  x-page: {id: port, category: first, icon: cable, scopes: [workspace, terminal]}
  x-groups: [{id: communication, title: Communication}]
  properties:
    speed: {title: Baud rate, type: integer, minimum: 1, default: 115200, x-group: communication}
)"),
                            {"serial", "serial"});
    registry.registerSchema("app",
                            std::make_shared<const SettingsSchema>(R"(version: 1
type: termaster.settings-schema
description: Appearance
content:
  type: object
  title: Appearance
  x-page: {id: appearance, category: second, scopes: [workspace]}
  properties:
    cursor: {title: Cursor shape, type: string, default: Block}
)"),
                            {"app", "appearance"});
    return registry;
}
} // namespace

class RegisteredSettingsTests final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        Q_INIT_RESOURCE(appSettingsSchema);
    }

    void elevationHandoff()
    {
        using Level      = ApplicationElevation::Level;
        const auto  id   = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto  path = QDir::temp().absoluteFilePath("Session Ω with spaces.termaster");
        QStringList args {"Termaster"};
        args.append(ApplicationElevation::arguments({path, id}));
        QCOMPARE(args.size(), 4);
        QCOMPARE(ApplicationElevation::resume(args, Level::Administrator).workspace, path);
        QCOMPARE(ApplicationElevation::resume(args, Level::Administrator).terminal, id);
        QVERIFY(ApplicationElevation::resume(args, Level::Standard).terminal.isEmpty());
        QVERIFY(ApplicationElevation::resume(args, Level::Unknown).terminal.isEmpty());
        args.last() = "invalid";
        QVERIFY(ApplicationElevation::resume(args, Level::Administrator).terminal.isEmpty());
        QVERIFY(ApplicationElevation::arguments({"relative", id}).isEmpty());
    }

    void isolatedProcessing()
    {
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        LineflowSettingsEditor editor(registry, widgets, nullptr, {}, nullptr);
        const QVariantMap      baseline {
            {    "mode",                        "lineflow"},
            {"lineflow", QVariantMap {{"type", "missing"}}},
            { "inplace",      QVariantMap {{"future", 47}}}
        };
        editor.setValue(baseline);
        auto* mode = editor.findChild<QComboBox*>("processingMode");
        QVERIFY(mode);
        mode->setCurrentIndex(0);
        mode->activated(0);
        QCOMPARE(editor.value().toMap().value("mode"), "bypass");
        QCOMPARE(editor.value().toMap().value("lineflow"), baseline.value("lineflow"));
        QCOMPARE(editor.value().toMap().value("inplace"), baseline.value("inplace"));
        editor.setValue(QVariantMap {
            {"mode", "invalid"}
        });
        QVERIFY(!editor.inputError().isEmpty());
    }

    void workspaceProcessing()
    {
        Settings           stored(QString {});
        ProcessorFavorites owner(stored.node("processing"));
        QVERIFY(owner.setIds({"unavailable"}));
        ProcessorFavoritesDraft draft(owner);
        ProcessorRegistry       registry;
        registerNativeProcessors(registry, "native");
        ProcessorFavoritesEditor editor(registry, nullptr);
        editor.setValue(draft.node().value("favorites"));
        auto* list = editor.findChild<QListWidget*>();
        QVERIFY(list && list->count());
        QVERIFY(list->item(0)->text().contains("unavailable"));
        list->item(0)->setCheckState(Qt::Unchecked);
        QVERIFY(draft.node().setValue("favorites", editor.value()));
        QCOMPARE(owner.ids(), QStringList {"unavailable"});
        QVERIFY(draft.apply(owner, nullptr));
        QVERIFY(owner.ids().isEmpty());
        QVERIFY(stored.contains("processing/favorites"));
        QVERIFY(draft.node().setValue("favorites", QStringList {"native.bypass"}));
        QVERIFY(owner.setIds({"external"}));
        QVERIFY(!draft.apply(owner, nullptr));
        QCOMPARE(owner.ids(), QStringList {"external"});
    }

    void endpoints()
    {
        SettingsRegistry registry("@app");
        SettingsPages::install(registry);
        using Scope = SettingsLayout::Scope;
        for (const QString module : {"Socket", "Console"})
        {
            QFile f(QFileInfo(__FILE__).dir().filePath("../../../src/" + module + "Terminal/Resources/Settings.yaml"));
            QVERIFY(f.open(QIODevice::ReadOnly));
            auto schema = SettingsPages::connection(module.toLower(), module, f.readAll());
            registry.registerSchema(module, schema, {module, "connections/" + module.toLower()});
            for (auto scope : {Scope::Application, Scope::Workspace, Scope::Session, Scope::Terminal})
            {
                const auto projected = SettingsSchema::forScope(schema, scope);
                Settings   stored(QString {});
                Settings   base(QString {});
                QVERIFY(base.setValue("transport/runAsAdministrator", true));
                if (module == "Console" && scope == Scope::Terminal)
                {
                    SettingsFormModel nonLocal(projected, SettingsOverlay(base.node(""), stored.node("")));
                    QVERIFY(!nonLocal.value("runAsAdministrator").toBool());
                }
                QVERIFY(stored.setValue("transport/host", "example.invalid"));
                QVERIFY(stored.setValue("transport/runAsAdministrator", true));
                SettingsFormModel draft(projected, SettingsOverlay(base.node(""), stored.node("")));
                if (module == "Console")
                {
                    QCOMPARE(bool(projected->field("runAsAdministrator")), scope == Scope::Terminal);
                    QCOMPARE(bool(projected->field("workingDirectory")), scope != Scope::Application);
                    draft.setValue("program", "cmd.exe");
                }
                else
                {
                    QCOMPARE(bool(projected->field("host")), scope == Scope::Session || scope == Scope::Terminal);
                    QCOMPARE(bool(projected->field("bindPort")), scope == Scope::Terminal);
                    QCOMPARE(bool(projected->field("port")), scope != Scope::Application);
                    QCOMPARE(bool(projected->field("bindAddress")), scope != Scope::Application);
                    draft.setValue("connectTimeoutMs", 4000);
                }
                QString error;
                QVERIFY2(draft.apply(&error), qPrintable(error));
                QCOMPARE(stored.value("transport/host"), "example.invalid");
                QCOMPARE(stored.value("transport/runAsAdministrator"), true);
            }
        }
        const auto terminal = registry.resolve().project({Scope::Terminal, "console"});
        QCOMPARE(terminal.selectedPage, "connections.console");
        QVERIFY(!terminal.searchText.contains("connections.socket"));
    }

    void serialTags()
    {
        const auto read = [](const QString& name) {
            QFile f(QFileInfo(__FILE__).dir().filePath("../../../src/SerialTerminal/Resources/" + name + ".yaml"));
            if (!f.open(QIODevice::ReadOnly))
            {
                throw std::runtime_error("Missing serial descriptor");
            }
            return std::make_shared<const SettingsSchema>(f.readAll());
        };
        auto serial = read("Settings");
        QVERIFY(!SettingsSchema::forScope(serial, SettingsLayout::Scope::Workspace)->field("portName"));
        QVERIFY(!serial->validate(serial->withDefaults()).isEmpty());
        SettingsWidgetRegistry widgets;
        Settings               base(QString {});
        Settings               local(QString {});
        SettingsFormModel      draft(read("WorkspaceSettings"), SettingsOverlay(base.node(""), local.node("")));
        SettingsFormWidget     form(draft, widgets);
        form.resize(710, 170);
        form.show();
        auto* input = form.findChild<QLineEdit*>("tagInput");
        auto* add   = form.findChild<QPushButton*>("addTag");
        QVERIFY(input && add);
        for (const QString text : {"250000", "500000", "921600"})
        {
            input->setText(text);
            QVERIFY(add->isEnabled());
            add->click();
        }
        QCOMPARE(draft.value("baudRates").toList().size(), 3);
        QVERIFY(!local.contains("serial/baudRates"));
        for (const QString text : {"0", "-1", "2147483648", "500000"})
        {
            input->setText(text);
            QVERIFY(!add->isEnabled());
        }
        input->clear();
        QApplication::processEvents();
        const auto capture = qEnvironmentVariable("TERMASTER_LAYOUT_CAPTURE");
        if (!capture.isEmpty())
        {
            QVERIFY(form.grab().save(capture));
        }
        for (auto* tag : form.findChildren<QToolButton*>())
        {
            if (tag->isVisible() && tag->text().startsWith("500000"))
            {
                tag->click();
            }
        }
        QCOMPARE(draft.value("baudRates").toList().size(), 2);
        QVERIFY(draft.apply());
        QCOMPARE(local.value("serial/baudRates").toList().size(), 2);
    }

    void switchTarget()
    {
        Settings               settings(QString {});
        SettingsWidgetRegistry widgets;
        PluginManager          manager(settings, {});
        auto&                  registry = manager.settingsRegistry();
        registry.registerLayout("@app", SettingsLayout(R"(version: 1
type: termaster.settings-layout
description: Transport fixture
content:
  categories: [{id: connections, title: Connections}]
  windows:
    terminal: {title: Terminal settings, initial: {connection-for-current-type: true}}
)"));
        registry.registerSchema("@app",
                                SettingsPages::general({
                                    {"one",  "First"},
                                    {"two", "Second"}
        }),
                                {"@app", "identity"});
        for (const QString type : {"one", "two"})
        {
            registry.registerSchema(type,
                                    SettingsPages::connection(type, type, R"(version: 1
type: termaster.settings-schema
description: Transport
content:
  type: object
  properties:
    address: {type: string, default: local}
)"),
                                    {type, "connections/" + type});
        }
        QString        selected = "one";
        SettingsDialog dialog(widgets, {});
        dialog.observe(
            manager,
            [&](const auto& r) { return r.resolve().project({SettingsLayout::Scope::Terminal, selected}); },
            [&](const auto& b) { return settings.node(b.node); });
        QCOMPARE(dialog.currentPage(), "connections.one");
        dialog.pageModel("connections.one")->setValue("address", "retained");
        selected = "two";
        dialog.switchTarget();
        QVERIFY(!dialog.pageModel("connections.one"));
        QCOMPARE(dialog.currentPage(), "connections.two");
        dialog.pageModel("connections.two")->setValue("address", "inactive");
        selected = "one";
        dialog.switchTarget();
        QCOMPARE(dialog.pageModel("connections.one")->value("address"), "retained");
        dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply)->click();
        QCOMPARE(settings.value("connections/one/address"), "retained");
        QVERIFY(!settings.contains("connections/two/address"));
    }

    void sharedPreferences()
    {
        SettingsRegistry registry("@app");
        SettingsPages::install(registry);
        QFile source(":/Termaster/App/TerminalAppearance.yaml");
        QVERIFY(source.open(QIODevice::ReadOnly));
        SettingsSchema combined(source.readAll());
        const auto     catalog = registry.resolve();
        using Scope            = SettingsLayout::Scope;
        for (auto scope : {Scope::Application, Scope::Workspace, Scope::Session, Scope::Terminal})
        {
            Settings base(QString {});
            Settings local(QString {});
            QVERIFY(base.setValue("appearance/fontSize", 12));
            auto tree = catalog.project({scope, "serial"});
            tree.categories.removeIf([](const auto& c) { return c.metadata.id != "terminal"; });
            tree.selectedPage = "terminal.fontColors";
            QSet<QString> paths;
            for (const auto& category : tree.categories)
            {
                if (category.metadata.id != "terminal")
                {
                    continue;
                }
                QCOMPARE(category.pages.size(), 5);
                for (const auto& page : category.pages)
                {
                    for (const auto& group : page.groups)
                    {
                        for (const auto& row : group.rows)
                        {
                            QCOMPARE(row.field().settingsPath, combined.field(row.key)->settingsPath);
                            paths.insert(row.field().settingsPath);
                        }
                    }
                }
            }
            QCOMPARE(paths.size(), 15);
            SettingsWidgetRegistry widgets;
            widgets.registerWidget("commandFavorites",
                                   [](const auto&, QWidget* parent) { return new FavoritesEditor(parent); });
            CommandRegistry commands;
            ActionLayouts   layouts(commands);
            widgets.registerPageBody("actionLayoutPage", [&](const auto& field, QWidget* parent) {
                return new ActionLayoutPage(commands, layouts, field, parent);
            });
            SettingsDialog dialog(widgets, {});
            dialog.setTree(tree, [&](const auto&) { return SettingsOverlay(base.node(""), local.node("")); });
            QVERIFY(dialog.selectPage("terminal.fontColors"));
            auto* font = dialog.pageModel("terminal.fontColors");
            QCOMPARE(font->schema().widget(), "terminalPreview");
            font->setValue("fontSize", 14);
            QVERIFY(font->apply());
            QCOMPARE(local.value("appearance/fontSize").toInt(), 14);
            font->restoreDefaults();
            QVERIFY(font->apply());
            QVERIFY(!local.contains("appearance/fontSize"));
            QCOMPARE(font->value("fontSize").toInt(), 12);
        }
    }

    void applicationLayout()
    {
        SettingsRegistry registry("@app");
        SettingsPages::install(registry);
        const auto catalog = registry.resolve();
        QVERIFY(catalog.diagnostics.isEmpty());
        QCOMPARE(catalog.windows.size(), 4);
        const auto tree = catalog.project({SettingsLayout::Scope::Application});
        QCOMPARE(tree.selectedPage, "interface.toolbars");
        QCOMPARE(tree.categories.at(0).pages.size(), 3);
        QCOMPARE(tree.categories.at(1).pages.size(), 3);
        QCOMPARE(tree.categories.at(1).pages.last().groups.first().rows.first().key, "embeddedStatus");
        QVERIFY(!catalog.project({SettingsLayout::Scope::Workspace}).searchText.contains("environment.logging"));
    }

    void contributedDrafts()
    {
        auto registry = fixture();
        registry.registerSchema("plugin",
                                std::make_shared<const SettingsSchema>(R"(version: 1
type: termaster.settings-schema
description: Extension
content:
  type: object
  x-page: {target: port}
  required: [speed, portName]
  properties:
    speed: {title: Show speed, type: integer, minimum: 1, default: 10, x-group: communication}
    portName: {type: string, minLength: 1, x-scopes: [terminal]}
)"),
                                {"plugin", "plugin"});
        SettingsWidgetRegistry widgets;
        Settings               settings(QString {});
        SettingsDialog         dialog(widgets, {});
        const auto             tree = registry.resolve().project({SettingsLayout::Scope::Workspace});
        dialog.setTree(tree, [&](const auto& binding) { return settings.node(binding.node); });
        dialog.show();
        auto* base  = dialog.pageModel("port");
        auto* extra = dialog.pageModel("port", "plugin");
        QVERIFY(base && extra && base != extra);
        QVERIFY(!extra->schema().field("portName"));
        QCOMPARE(dialog.findChildren<QGroupBox*>().size(), 1);
        auto* apply = dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply);
        base->setValue("speed", 9600);
        extra->setValue("speed", 0);
        apply->click();
        QVERIFY(!settings.contains("serial/speed"));
        extra->setValue("speed", 30);
        QVERIFY(settings.setValue("plugin/speed", 12));
        apply->click();
        QVERIFY(!settings.contains("serial/speed"));
        extra->reload();
        extra->setValue("speed", 40);
        apply->click();
        QCOMPARE(settings.value("serial/speed").toInt(), 9600);
        QCOMPARE(settings.value("plugin/speed").toInt(), 40);
        QVERIFY(!settings.contains("plugin/portName"));
        const auto capture = qEnvironmentVariable("TERMASTER_LAYOUT_CAPTURE");
        if (!capture.isEmpty())
        {
            QApplication::processEvents();
            QVERIFY(dialog.grab().save(capture));
        }
    }

    void liveProviders()
    {
        SettingsWidgetRegistry widgets;
        Settings               settings(QString {});
        PluginManager          manager(settings, {});
        auto&                  registry = manager.settingsRegistry();
        registry                        = fixture();
        SettingsDialog dialog(widgets, {});
        dialog.observe(
            manager,
            [](const auto& r) { return r.resolve().project({SettingsLayout::Scope::Workspace}); },
            [&](const auto& b) { return settings.node(b.node); });
        dialog.show();
        auto* base = dialog.pageModel("port");
        base->setValue("speed", 42);
        for (int i = 0; i < 3; ++i)
        {
            registry.registerSchema("extra",
                                    std::make_shared<const SettingsSchema>(R"(version: 1
type: termaster.settings-schema
description: Extension
content:
  type: object
  x-page: {target: port}
  properties:
    show: {title: Show speed, type: boolean, default: true, x-group: communication}
)"),
                                    {"extra", "extra"});
            manager.pluginStarted("extra");
            QPointer<SettingsFormModel> extra = dialog.pageModel("port", "extra");
            QVERIFY(extra);
            extra->setValue("show", false);
            QString cause;
            manager.settingsRemovalRequested("extra", cause);
            QVERIFY(!cause.isEmpty());
            cause.clear();
            manager.settingsRemovalRequested("serial", cause);
            QVERIFY(!cause.isEmpty());
            extra->reload();
            cause.clear();
            manager.settingsRemovalRequested("extra", cause);
            QVERIFY(cause.isEmpty());
            QTimer::singleShot(0, extra, [extra] { extra->setValue("show", true); });
            manager.settingsRemoving("extra");
            registry.removeOwner("extra");
            QVERIFY(!extra);
            QApplication::processEvents();
            QCOMPARE(dialog.currentPage(), "port");
            QCOMPARE(dialog.pageModel("port"), base);
            QCOMPARE(base->value("speed"), 42);
        }
        base->reload();
        manager.settingsRemoving("serial");
        QCOMPARE(dialog.currentPage(), "appearance");
    }

    void resetCurrentPage()
    {
        SettingsWidgetRegistry widgets;
        Settings               parent(QString {});
        Settings               local(QString {});
        QVERIFY(parent.setValue("serial/speed", 9600));
        QVERIFY(local.setValue("serial/speed", 9600));
        const auto tree = fixture().resolve().project({SettingsLayout::Scope::Workspace});
        const auto bind = [&](const auto& b) { return SettingsOverlay(parent.node(b.node), local.node(b.node)); };
        for (bool cancel : {true, false})
        {
            SettingsDialog dialog(widgets, {});
            dialog.setTree(tree, bind);
            dialog.show();
            auto* buttons = dialog.findChild<QDialogButtonBox*>();
            auto* source  = dialog.findChild<QLabel*>("source_speed");
            QVERIFY(source);
            QCOMPARE(source->text(), "Workspace");
            QVERIFY(dialog.findChild<QToolButton*>("reset_speed")->isVisible());
            const auto capture = qEnvironmentVariable("TERMASTER_LAYOUT_CAPTURE");
            if (!capture.isEmpty())
            {
                QApplication::processEvents();
                QVERIFY(dialog.grab().save(capture));
            }
            dialog.pageModel("appearance")->setValue("cursor", "Bar");
            buttons->button(QDialogButtonBox::RestoreDefaults)->click();
            QCOMPARE(source->text(), "Application");
            QVERIFY(local.contains("serial/speed"));
            QCOMPARE(dialog.pageModel("appearance")->value("cursor"), "Bar");
            buttons->button(cancel ? QDialogButtonBox::Cancel : QDialogButtonBox::Ok)->click();
            QCOMPARE(local.contains("serial/speed"), cancel);
            QCOMPARE(local.contains("appearance/cursor"), !cancel);
        }
    }

    void navigation()
    {
        SettingsWidgetRegistry widgets;
        Settings               settings(QString {});
        SettingsDialog         dialog(widgets, {});
        const auto             tree = fixture().resolve().project({SettingsLayout::Scope::Workspace});
        const auto             bind = [&](const auto& binding) { return settings.node(binding.node); };
        dialog.setTree(tree, bind);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QCOMPARE(dialog.windowTitle(), "Workspace settings");
        QCOMPARE(dialog.currentPage(), "port");
        auto* navigation = dialog.findChild<QTreeView*>("settingsTree");
        QCOMPARE(navigation->model()->rowCount(), 2);
        QCOMPARE(dialog.findChildren<SettingsFormWidget*>().size(), 1);
        auto* search = dialog.findChild<QLineEdit*>("settingsSearch");
        search->setText("no match");
        QVERIFY(dialog.currentPage().isEmpty());
        search->setText("CURSOR");
        QCOMPARE(dialog.currentPage(), "appearance");
        search->clear();
        dialog.setTree(tree, bind);
        QCOMPARE(dialog.currentPage(), "appearance");
        navigation->setFocus();
        QTest::keyClick(navigation, Qt::Key_Home);
        QCOMPARE(dialog.currentPage(), "port");
        const auto capture = qEnvironmentVariable("TERMASTER_LAYOUT_CAPTURE");
        if (!capture.isEmpty())
        {
            QVERIFY(dialog.grab().save(capture));
        }
    }
};

QTEST_MAIN(RegisteredSettingsTests)
#include "RegisteredSettingsTests.moc"
