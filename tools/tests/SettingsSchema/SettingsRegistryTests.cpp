#include "../SettingsVariantFixture.h"

#include <QtTest>
#include <Termaster/Core/SettingsRegistry.h>
#include <stdexcept>

namespace
{
SettingsLayout layout()
{
    return SettingsLayout(R"(version: 1
type: termaster.settings-layout
description: Test windows
content:
  categories: [{id: connections, title: Connections}]
  windows:
    terminal: {title: Terminal, initial: {connection-for-current-type: true}}
)");
}

std::shared_ptr<const SettingsSchema> schema(const QByteArray& page,
                                             const QByteArray& fields,
                                             const QByteArray& groups = "[]")
{
    return std::make_shared<const SettingsSchema>(
        "version: 1\ntype: termaster.settings-schema\ndescription: Test\ncontent:\n"
        "  type: object\n  title: Test\n  x-page: {"
        + page + "}\n  x-groups: " + groups + "\n  properties: {" + fields + "}\n");
}

void serial(SettingsRegistry& registry)
{
    registry.registerSchema(
        "serial",
        schema("id: serial, category: connections, scopes: [terminal, workspace], terminal-type: serial",
               "rate: {type: integer, x-group: line}",
               "[{id: line, title: Line}]"),
        {"serial", "serial"});
}
using Scope = SettingsLayout::Scope;
QStringList pageIds(const SettingsRegistry::Tree& tree)
{
    QStringList ids;
    for (const auto& category : tree.categories)
    {
        for (const auto& page : category.pages)
        {
            ids.append(page.metadata.id);
        }
    }
    return ids;
}

/** All proposed page identities, with synthetic fields for the unmigrated pages. */
SettingsRegistry::Catalog builtIns(bool reverse)
{
    SettingsRegistry registry("app");
    registry.registerLayout("app", SettingsLayout(R"(version: 1
type: termaster.settings-layout
description: Test matrix
content:
  categories:
    - {id: environment, title: Environment, order: 10}
    - {id: interface, title: Interface, order: 20}
    - {id: terminal, title: Terminal, order: 30}
    - {id: connections, title: Connections, order: 40}
    - {id: processing, title: Processing, order: 50}
  windows:
    application: {title: Application, initial: interface.toolbars}
    workspace: {title: Workspace, initial: terminal.fontColors}
    session: {title: Session, initial: terminal.fontColors}
    terminal: {title: Terminal, category-order: {connections: 5}, initial: {connection-for-current-type: true}}
)"));

    QList<QByteArray> pages {"environment.shortcuts",
                             "environment.plugins",
                             "environment.logging",
                             "interface.toolbars",
                             "interface.statusBars",
                             "terminal.fontColors",
                             "terminal.screen",
                             "terminal.input",
                             "terminal.sending",
                             "terminal.commands",
                             "connections.general",
                             "connections.serial",
                             "connections.socket",
                             "connections.console",
                             "processing.lineflow",
                             "processing.processors",
                             "processing.favorites"};
    const auto        all = QByteArray("[application, workspace, session, terminal]");
    for (qsizetype i = 0; i < pages.size(); ++i)
    {
        const auto position = reverse ? pages.size() - 1 - i : i;
        const auto id       = pages[position];
        const auto category = id.first(id.indexOf('.'));
        const auto name     = id.sliced(category.size() + 1);
        auto       scopes   = all;
        QByteArray extra;
        QByteArray fields = name + ": {type: string}";
        if (category == "environment" || category == "interface")
        {
            scopes = "[application]";
        }
        else if (name == "general" || name == "lineflow")
        {
            scopes = "[terminal]";
        }
        else if (category == "processing")
        {
            scopes = "[workspace]";
        }
        else if (category == "connections")
        {
            extra = ", terminal-type: " + name;
            if (name == "serial")
            {
                fields += ", portName: {type: string, x-scopes: [terminal]}";
            }
        }
        const auto bytes = QByteArray("version: 1\ntype: termaster.settings-schema\ndescription: Matrix\ncontent:\n"
                                      "  type: object\n  title: ")
                         + (reverse ? "Translated" : "Test") + "\n  x-page: {id: " + id + ", category: " + category
                         + ", scopes: " + scopes + ", order: " + QByteArray::number(position) + extra
                         + "}\n  properties: {" + fields + "}\n";
        registry.registerSchema("app", std::make_shared<const SettingsSchema>(bytes), {"app", QString::fromUtf8(id)});
    }
    registry.registerSchema("speeds",
                            schema("target: connections.serial, scopes: [workspace]",
                                   "baudRates: {type: array, x-group: speeds}",
                                   "[{id: speeds}]"),
                            {"speeds", "serial"});
    return registry.resolve();
}
} // namespace

class SettingsRegistryTests final : public QObject
{
    Q_OBJECT

private slots:
    void windowMatrix()
    {
        const auto catalog  = builtIns(false);
        const auto reversed = builtIns(true);
        QVERIFY(catalog.diagnostics.isEmpty());
        for (const auto scope : {Scope::Application, Scope::Workspace, Scope::Session, Scope::Terminal})
        {
            for (const QString type : QStringList {"serial", "socket", "console"})
            {
                const SettingsRegistry::Target target {scope, type};
                const auto                     tree = catalog.project(target);
                const auto                     ids  = pageIds(tree);
                QCOMPARE(ids, pageIds(reversed.project(target)));
                QCOMPARE(tree.categories.size(), scope == Scope::Application ? 4 : scope == Scope::Session ? 2 : 3);
                QCOMPARE(ids.size(), scope == Scope::Application ? 13 : scope == Scope::Workspace ? 10 : 8);
                QCOMPARE(tree.searchText.size(), ids.size());
                const auto expected = scope == Scope::Terminal    ? "connections." + type :
                                      scope == Scope::Application ? QString("interface.toolbars") :
                                                                    QString("terminal.fontColors");
                QCOMPARE(tree.selectedPage, expected);
                QCOMPARE(tree.categories.first().metadata.id,
                         scope == Scope::Terminal    ? "connections" :
                         scope == Scope::Application ? "environment" :
                                                       "terminal");
                const auto text = tree.searchText.values().join(' ');
                QCOMPARE(text.contains("portName"), scope == Scope::Terminal && type == "serial");
                QCOMPARE(text.contains("baudRates"), scope == Scope::Workspace);
                for (const QString provider : QStringList {"serial", "socket", "console"})
                {
                    const bool eligible = scope != Scope::Terminal || type == provider;
                    QCOMPARE(ids.contains("connections." + provider), eligible);
                    QCOMPARE(text.contains(provider), eligible);
                }
            }
        }
        QCOMPARE(catalog.project({Scope::Terminal, "socket", "connections.serial"}).selectedPage, "connections.socket");
        QCOMPARE(catalog.project({Scope::Terminal, "socket", "terminal.input"}).selectedPage, "terminal.input");
        QCOMPARE(catalog.project({Scope::Terminal, "unknown"}).selectedPage, "connections.general");
    }

    void orderAndCycles()
    {
        SettingsRegistry registry("app");
        registry.registerLayout("app", layout());
        const auto add = [&](const QByteArray& id, const QByteArray& placement) {
            registry.registerSchema("app",
                                    schema("id: " + id + ", category: connections, scopes: [terminal], " + placement,
                                           "x: {type: integer}"),
                                    {"app", QString::fromUtf8(id)});
        };
        add("b", "order: 0, after: a");
        add("a", "order: 0, after: b");
        add("d", "order: 10, before: a");
        add("c", "order: 1, before: absent");
        add("e", "order: 0, after: c");
        add("f", "order: 0, after: c");
        const auto tree = registry.resolve().project({Scope::Terminal});
        QCOMPARE(tree.diagnostics.size(), 2);
        QCOMPARE(pageIds(tree), QStringList({"b", "c", "e", "f", "d", "a"}));
        QCOMPARE(tree.selectedPage, "b");
    }

    void activeRowsAndGroups()
    {
        SettingsRegistry registry("app");
        registry.registerLayout("app", layout());
        serial(registry);
        registry.registerSchema(
            "extra",
            schema("target: serial, scopes: [terminal]",
                   "value: {x-group: line, x-order: 5, x-before: serial/rate}, other: {x-group: extras}",
                   "[{id: extras, before: line, order: 100}]"),
            {"extra", "extra"});
        auto bytes = settingsVariantFixture();
        bytes.replace("content:\n",
                      "content:\n  title: Variables\n  x-page: {id: v, category: connections, scopes: [terminal]}\n");
        registry.registerSchema("app", std::make_shared<const SettingsSchema>(bytes), {"app", "variants"});
        const auto catalog = registry.resolve();
        const auto tree    = catalog.project({Scope::Terminal, "serial"});
        QCOMPARE(tree.selectedPage, "serial");
        const auto& groups = tree.categories.first().pages.last().groups;
        QCOMPARE(groups.first().metadata.id, "extras");
        QCOMPARE(groups.last().rows.first().key, "value");
        QVERIFY(!tree.searchText.value("v").contains("maxBytes"));
        const auto changed = catalog.project(
            {Scope::Terminal, "serial", {}, [](const auto&, const auto&) { return QString("varint"); }});
        QVERIFY(changed.searchText.value("v").contains("maxBytes"));
        QVERIFY(!changed.searchText.value("v").contains("options"));
        registry.removeOwner("app");
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.resolve().project({Scope::Terminal}));
    }

    void providersAndExtensions()
    {
        SettingsRegistry registry("app");
        registry
            .registerSchema("monitor",
                            schema("target: serial, scopes: [terminal]",
                                   "rate: {type: boolean, x-group: line}, log: {type: boolean, x-group: diagnostics}",
                                   "[{id: diagnostics}]"),
                            {"monitor", "plugins/monitor"});
        QCOMPARE(registry.resolve().diagnostics.size(), 1);
        serial(registry);
        QVERIFY(registry.resolve().categories.isEmpty());
        registry.registerLayout("app", layout());
        const auto snapshot = registry.resolve();
        QVERIFY(snapshot.diagnostics.isEmpty());
        const auto groups = snapshot.categories.first().pages.first().groups;
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups.first().metadata.id, "diagnostics");
        QCOMPARE(groups.last().rows.size(), 2);
        const auto row = groups.last().rows.first();
        QCOMPARE(row.binding.node, "plugins/monitor");
        QCOMPARE(row.field().type, "boolean");
        QCOMPARE(row.scopes, SettingsLayout::Scopes(SettingsLayout::Scope::Terminal));

        registry.removeOwner("serial");
        QVERIFY(registry.resolve().categories.first().pages.isEmpty());
        serial(registry);
        QCOMPARE(registry.resolve().categories.first().pages.first().groups.size(), 2);
        registry.removeOwner("monitor");
        QCOMPARE(registry.resolve().categories.first().pages.first().groups.size(), 1);
        QCOMPARE(row.field().key, "rate");
    }

    void rejectInvalidRegistration()
    {
        SettingsRegistry registry("app");
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.registerLayout("foreign", layout()));
        registry.registerLayout("app", layout());
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.registerLayout("app", layout()));
        serial(registry);
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, serial(registry));
        const auto extension = schema("target: serial", "x: {type: boolean}");
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.registerSchema("p", extension, {"serial", "p"}));
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.registerSchema("p", extension, {"p", "../serial"}));
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.registerSchema("p", extension, {"p", "serial/rate"}));
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                                 registry.registerSchema("p",
                                                         schema("target: serial", "x: {type: boolean}", "[{id: line}]"),
                                                         {"p", "p"}));
        registry.registerSchema("p", extension, {"p", "p"});
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.registerSchema("p", extension, {"p", "other"}));
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                                 registry.registerSchema("other",
                                                         schema("target: serial", "z: {x-settings-path: x}"),
                                                         {"other", "p"}));
        QVERIFY(registry.resolve().diagnostics.isEmpty());
    }

    void suspendDependencies()
    {
        SettingsRegistry registry("app");
        registry.registerLayout("app", layout());
        serial(registry);
        registry.registerSchema("one",
                                schema("target: serial", "a: {x-group: other}", "[{id: extra}]"),
                                {"one", "one"});
        registry.registerSchema("two", schema("target: serial", "b: {x-group: extra}"), {"two", "two"});
        registry.registerSchema("bad", schema("target: serial", "c: {x-scopes: [application]}"), {"bad", "bad"});
        QCOMPARE(registry.resolve().diagnostics.size(), 3);
        registry.registerSchema("three",
                                schema("target: serial", "d: {x-group: other}", "[{id: other}]"),
                                {"three", "three"});
        const auto result = registry.resolve();
        QCOMPARE(result.diagnostics.size(), 1);
        QCOMPARE(result.diagnostics.first().owner, "bad");
        QCOMPARE(result.categories.first().pages.first().groups.size(), 3);
        registry.removeOwner("three");
        QCOMPARE(registry.resolve().diagnostics.size(), 3);
    }
};

QTEST_GUILESS_MAIN(SettingsRegistryTests)
#include "SettingsRegistryTests.moc"
