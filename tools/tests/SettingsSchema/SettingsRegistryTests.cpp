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
} // namespace

class SettingsRegistryTests final : public QObject
{
    Q_OBJECT

private slots:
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
