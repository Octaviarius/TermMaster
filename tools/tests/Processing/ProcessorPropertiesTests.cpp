#include <QTest>
#include <Termaster/Core/Processing/ProcessorRegistry.h>
#include <Termaster/Core/SettingsSchema.h>
#include <algorithm>

namespace
{
QByteArray schema()
{
    return R"(version: 1
type: termaster.settings-schema
description: Property fixture
content:
  type: object
  properties:
    value: {type: integer, minimum: 0, maximum: 20, default: 1}
    label: {type: string, default: schema}
    nested:
      type: object
      properties:
        a: {type: integer, default: 1}
        b: {type: integer, default: 2}
)";
}
class PropertyFixture final : public Processor
{
public:
    explicit PropertyFixture(QVariantMap configuration) : _configuration(std::move(configuration))
    {
    }
    QVariantMap configuration() const override
    {
        return _configuration;
    }
    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        if (callbacks.output)
        {
            callbacks.output(std::move(input));
        }
        if (callbacks.completed)
        {
            callbacks.completed({});
        }
        return AcceptResult::Accepted;
    }
    void cancel(std::function<void()> done) override
    {
        if (done)
        {
            done();
        }
    }

private:
    QVariantMap _configuration;
};
ProcessorRegistry::Definition line(const QString& id, const QVariantList& nodes, const QVariantMap& defaults = {})
{
    return {id, id, "lineflow", {{"nodes", nodes}}, {}, defaults, {}, {}};
}
QVariantMap leaf(const QString& name, const QString& type, const QVariantMap& configuration = {})
{
    return {
        {         "name",          name},
        {         "type",          type},
        {"configuration", configuration}
    };
}
void registerFixture(ProcessorRegistry& registry, QList<QVariantMap>& created)
{
    ProcessorCatalog::Type type {"fixture",
                                 "Fixture title",
                                 schema(),
                                 [&created](const QVariantMap& configuration, const auto&, QString*) {
                                     created.append(configuration);
                                     return std::make_unique<PropertyFixture>(configuration);
                                 }};
    type.defaults = {
        {"value", 5}
    };
    registry.registerType("native", std::move(type));
}
} // namespace

class ProcessorPropertiesTests final : public QObject
{
    Q_OBJECT
private slots:
    void nativeRootDefaultsAndOverridesAreMetadataOnly()
    {
        ProcessorRegistry  registry;
        QList<QVariantMap> created;
        registerFixture(registry, created);
        QString    error;
        const auto nodes = registry.properties("fixture",
                                               {
                                                   {"label", "stored"}
        },
                                               {{"value", 9}},
                                               &error);
        QVERIFY2(nodes, qPrintable(error));
        QCOMPARE(nodes->size(), 1);
        const auto snapshot = nodes->first();
        QVERIFY(snapshot.path.isEmpty());
        QCOMPARE(snapshot.type, QString("fixture"));
        QCOMPARE(snapshot.title, QString("Fixture title"));
        QCOMPARE(snapshot.settingsSchema, schema());
        QCOMPARE(snapshot.inheritedConfiguration.value("value").toInt(), 5);
        QCOMPARE(snapshot.inheritedConfiguration.value("label").toString(), "stored");
        QCOMPARE(snapshot.configuration.value("value").toInt(), 9);
        QVERIFY(created.isEmpty());
        QVERIFY(registry.canRemoveOwner("native"));
        QVERIFY(registry.removeOwner("native"));
        QCOMPARE(snapshot.title, QString("Fixture title"));
        QCOMPARE(snapshot.configuration.value("value").toInt(), 9);
        QCOMPARE(snapshot.settingsSchema, schema());
    }

    void nestedRepeatedOccurrencesMatchRuntimePrecedence()
    {
        ProcessorRegistry  registry;
        QList<QVariantMap> created;
        registerFixture(registry, created);
        const auto branch = line("branch",
                                 {
                                     leaf("item", "fixture", {{"value", 3}, {"opaque", "kept"}}
                                       )
        },
                                 {{"overrides",
                                   QVariantMap {{"item", QVariantMap {{"value", 2}, {"label", "branch-default"}}}}}});
        const auto root   = line("root",
                                 {
                                     leaf("left", "branch"),
                                     leaf("right", "branch"),
                                     leaf("last", "fixture")
        },
                                 {{"overrides",
                                   QVariantMap {{"left/item", QVariantMap {{"value", 4}}},
                                                {"right/item", QVariantMap {{"label", "root-default"}}}}}});
        QString    error;
        QVERIFY2(registry.publishDefinitions("workspace", {branch, root}, &error), qPrintable(error));
        const QVariantMap stored {
            {"overrides", QVariantMap {{"left/item", QVariantMap {{"label", "stored"}}}}}
        };
        const QVariantMap overrides {
            { "left/item",                       QVariantMap {{"value", 9}}},
            {"right/item", QVariantMap {{"nested", QVariantMap {{"b", 8}}}}}
        };
        auto nodes = registry.properties("root", stored, overrides, &error);
        QVERIFY2(nodes, qPrintable(error));
        QCOMPARE(nodes->size(), 9);
        nodes->removeIf([](const auto& node) { return node.path.section('/', -1).startsWith('@'); });
        QCOMPARE(nodes->size(), 3);
        QCOMPARE(nodes->at(0).path, QString("left/item"));
        QCOMPARE(nodes->at(1).path, QString("right/item"));
        QCOMPARE(nodes->at(2).path, QString("last"));
        QCOMPARE(nodes->at(0).inheritedConfiguration.value("value").toInt(), 4);
        QCOMPARE(nodes->at(0).inheritedConfiguration.value("label").toString(), "stored");
        QCOMPARE(nodes->at(0).configuration.value("value").toInt(), 9);
        QCOMPARE(nodes->at(0).configuration.value("opaque").toString(), "kept");
        QCOMPARE(nodes->at(1).inheritedConfiguration.value("value").toInt(), 2);
        QCOMPARE(nodes->at(1).inheritedConfiguration.value("label").toString(), "root-default");
        QCOMPARE(nodes->at(1).inheritedConfiguration.value("nested").toMap().value("b").toInt(), 2);
        QCOMPARE(nodes->at(1).configuration.value("nested").toMap().value("a").toInt(), 1);
        QCOMPARE(nodes->at(1).configuration.value("nested").toMap().value("b").toInt(), 8);
        QCOMPARE(nodes->at(2).configuration.value("value").toInt(), 5);
        QVERIFY(created.isEmpty());
        QVERIFY(registry.canRemoveOwner("native"));
        auto prepared = registry.prepare("root", stored, {}, &error);
        QVERIFY2(prepared, qPrintable(error));
        auto runtime = prepared->instantiate(overrides, &error);
        QVERIFY2(runtime, qPrintable(error));
        QCOMPARE(created.size(), nodes->size());
        for (qsizetype index = 0; index < created.size(); ++index)
        {
            QCOMPARE(created[index], nodes->at(index).configuration);
        }
        runtime.reset();
        prepared.reset();
        QTRY_VERIFY(registry.canRemoveOwner("native"));
    }

    void providerIsOneEditableLeafWithoutExecutingProviderCode()
    {
        ProcessorRegistry          registry;
        int                        validations  = 0;
        int                        preparations = 0;
        ProcessorCatalog::Provider provider;
        provider.validate = [&](const auto&, QString*) {
            ++validations;
            return true;
        };
        provider.prepare = [&](const auto&, const auto&, const auto&, const auto&, QString*) {
            ++preparations;
            return ProcessorCatalog::Type::Factory {};
        };
        registry.registerProvider("provider", "code-kind", std::move(provider));
        ProcessorRegistry::Definition code {"saved-code",
                                            "Saved code",
                                            "code-kind",
                                            {{"code", "opaque"}},
                                            schema(),
                                            {{"value", 6}},
                                            {},
                                            {"missing.reference"}};
        QVERIFY(registry.publishDefinitions("workspace", {code}));
        validations = 0;
        QString error;
        auto    properties = registry.properties("saved-code",
                                                 {
        },
                                                 {{"value", 8}},
                                                 &error);
        QVERIFY2(properties, qPrintable(error));
        QCOMPARE(properties->size(), 1);
        QVERIFY(properties->first().path.isEmpty());
        QCOMPARE(properties->first().inheritedConfiguration.value("value").toInt(), 6);
        QCOMPARE(properties->first().configuration.value("value").toInt(), 8);
        QCOMPARE(validations, 0);
        QCOMPARE(preparations, 0);
        QVERIFY(registry.removeOwner("provider"));
        // Unavailable providers remain configurable from their saved schema and defaults.
        QVERIFY(registry.properties("saved-code", {}, {}, &error));
        QCOMPARE(properties->first().title, QString("Saved code"));
    }

    void inlineSourcePropertiesAreGenericOwnedParameterMetadata()
    {
        ProcessorRegistry registry;
        int               factoryCalls  = 0;
        int               metadataCalls = 0;
        QByteArray        descriptor    = R"(version: 1
type: termaster.settings-schema
description: Language parameters
content:
  type: object
  title: Language options
  x-groups:
    - {id: text, title: Text options, order: 3}
  properties:
    prefix:
      type: string
      title: Prefix text
      default: hello
      x-settings-path: formatting/prefix
      x-group: text
      x-order: 4
    count: {type: integer, minimum: 0, default: 2}
)";
        auto              tools         = std::make_shared<ProcessorCatalog::SourceTools>();
        tools->inlineDefinition =
            [&](const QString& id, const QString& title, int channels, const QVariantMap& configuration) {
                ++metadataCalls;
                if (id != "inline.fixture" || title != "Inline fixture" || channels != 1)
                {
                    return QVariantMap {};
                }
                return QVariantMap {
                    {"settingsSchema", QString::fromUtf8(descriptor)},
                    {"defaults", configuration.value("parameters", QVariantMap {})}
                };
            };
        ProcessorCatalog::Provider provider;
        provider.sourceTools = tools;
        provider.prepare     = [&](const auto&, const auto&, const auto&, const auto&, QString*) {
            ++factoryCalls;
            return ProcessorCatalog::Type::Factory {};
        };
        registry.registerProvider("language", "fixture-language", std::move(provider));
        ProcessorCatalog::Type type;
        type.id             = "inline.fixture";
        type.title          = "Inline fixture";
        type.settingsSchema = R"(version: 1
type: termaster.settings-schema
description: Outer configuration
content:
  type: object
  properties: {}
)";
        type.editor         = {
            {"inlineCode",               true},
            {"sourceKind", "fixture-language"}
        };
        type.defaults = {
            {"parameters", QVariantMap {{"retained", "default"}}}
        };
        type.create = [&](const auto&, const auto&, QString*) {
            ++factoryCalls;
            return std::unique_ptr<Processor> {};
        };
        registry.registerType("native-inline", std::move(type));
        const QVariantMap stored {
            {    "source",    QVariantMap {{"code", "Never execute this"}}},
            {    "opaque",                                         "outer"},
            {"parameters", QVariantMap {{"count", 3}, {"unknown", "kept"}}}
        };
        QString    error;
        const auto resolved = registry.resolveConfiguration("inline.fixture", stored, {}, &error);
        QVERIFY2(resolved, qPrintable(error));
        QCOMPARE(resolved->value("parameters").toMap().value("retained").toString(), "default");
        auto nodes = registry.properties("inline.fixture",
                                         stored,
                                         {
                                             {"parameters", QVariantMap {{"count", 7}}}
        },
                                         &error);
        QVERIFY2(nodes, qPrintable(error));
        QCOMPARE(nodes->size(), 1);
        const auto           snapshot = nodes->first();
        const SettingsSchema checked(snapshot.settingsSchema);
        QCOMPARE(checked.groups().first().title, "Text options");
        const auto prefix = std::find_if(checked.fields().cbegin(), checked.fields().cend(), [](const auto& field) {
            return field.key == "prefix";
        });
        QVERIFY(prefix != checked.fields().cend());
        QCOMPARE(prefix->settingsPath, "parameters/formatting/prefix");
        QCOMPARE(prefix->title, "Prefix text");
        QCOMPARE(prefix->group, "text");
        QCOMPARE(prefix->order, 4);
        const auto inherited = snapshot.inheritedConfiguration.value("parameters").toMap();
        const auto effective = snapshot.configuration.value("parameters").toMap();
        QCOMPARE(inherited.value("count").toInt(), 3);
        QCOMPARE(effective.value("count").toInt(), 7);
        QCOMPARE(effective.value("formatting").toMap().value("prefix").toString(), "hello");
        QCOMPARE(effective.value("retained").toString(), "default");
        QCOMPARE(effective.value("unknown").toString(), "kept");
        QCOMPARE(snapshot.configuration.value("source"), stored.value("source"));
        QCOMPARE(snapshot.configuration.value("opaque").toString(), "outer");
        auto branch = line("inline-branch", {leaf("source", "inline.fixture", stored)});
        auto root   = line("inline-root", {leaf("left", "inline-branch"), leaf("right", "inline-branch")});
        QVERIFY2(registry.publishDefinitions("workspace", {branch, root}, &error), qPrintable(error));
        nodes = registry.properties("inline-root",
                                    {
        },
                                    {{"left/source", QVariantMap {{"parameters", QVariantMap {{"count", 9}}}}}},
                                    &error);
        QVERIFY2(nodes, qPrintable(error));
        nodes->removeIf([](const auto& node) { return node.path.section('/', -1).startsWith('@'); });
        QCOMPARE(nodes->size(), 2);
        QCOMPARE(nodes->at(0).path, "left/source");
        QCOMPARE(nodes->at(1).path, "right/source");
        QCOMPARE(nodes->at(0).configuration.value("parameters").toMap().value("count").toInt(), 9);
        QCOMPARE(nodes->at(1).configuration.value("parameters").toMap().value("count").toInt(), 3);
        QVERIFY(!registry.properties("inline.fixture",
                                     stored,
                                     {
                                         {"parameters", QVariantMap {{"count", "wrong"}}}
        },
                                     &error));
        QVERIFY(error.contains("parameter"));
        const auto validDescriptor = descriptor;
        descriptor.replace("minimum: 0, default: 2", "minimum: 0, default: invalid");
        QVERIFY(!registry.properties("inline.fixture", stored, {}, &error));
        QVERIFY(error.contains("default"));
        descriptor = validDescriptor;
        descriptor = R"(version: 1
type: termaster.settings-schema
description: Variant parameters
content:
  type: object
  properties:
    mode: {type: string, default: text}
  required: [mode]
  oneOf:
    - properties:
        mode: {const: text}
        text: {type: string, default: sample, x-settings-path: text/value}
      required: [mode, text]
    - properties:
        mode: {const: numeric}
        number: {type: integer, default: 4}
      required: [mode, number]
)";
        nodes      = registry.properties("inline.fixture", stored, {}, &error);
        QVERIFY2(nodes, qPrintable(error));
        const SettingsSchema variant(nodes->first().settingsSchema);
        QCOMPARE(variant.discriminator(), "mode");
        for (const auto& field : variant.fields())
        {
            QVERIFY(field.settingsPath.startsWith("parameters/"));
            if (field.key == "text")
            {
                QCOMPARE(field.settingsPath, "parameters/text/value");
                QCOMPARE(field.variants, QStringList {"text"});
            }
        }
        descriptor = "not a descriptor";
        QVERIFY(!registry.properties("inline.fixture", stored, {}, &error));
        QVERIFY(!error.isEmpty());
        descriptor = R"(version: 1
type: termaster.settings-schema
description: Empty parameters
content: {type: object, properties: {}}
)";
        nodes      = registry.properties("inline.fixture", stored, {}, &error);
        QVERIFY2(nodes, qPrintable(error));
        const SettingsSchema empty(nodes->first().settingsSchema);
        QVERIFY(empty.fields().isEmpty());
        QCOMPARE(factoryCalls, 0);
        QVERIFY(metadataCalls > 0);
        tools.reset();
        QVERIFY(registry.removeOwner("language"));
        const SettingsSchema retained(snapshot.settingsSchema);
        QCOMPARE(retained.fields().size(), 2);
        QCOMPARE(snapshot.configuration.value("parameters").toMap(), effective);
    }

    void missingAddressesInvalidOverridesAndCyclesReject()
    {
        ProcessorRegistry  registry;
        QList<QVariantMap> created;
        registerFixture(registry, created);
        QString error;
        QVERIFY(!registry.properties("missing", {}, {}, &error));
        QVERIFY(error.contains("Unavailable"));
        auto root = line("root", {leaf("item", "fixture")});
        QVERIFY(registry.publishDefinitions("workspace", {root}));
        QVERIFY(!registry.properties("root",
                                     {
        },
                                     {{"missing", QVariantMap {}}},
                                     &error));
        QVERIFY(error.contains("occurrence"));
        QVERIFY(!registry.properties("root",
                                     {
        },
                                     {{"item", 3}},
                                     &error));
        QVERIFY(!registry.properties("root",
                                     {
        },
                                     {{"item", QVariantMap {{"value", 30}}}},
                                     &error));
        QVERIFY(error.contains("configuration"));
        QVERIFY(!registry.properties("fixture",
                                     {
        },
                                     {{"value", "wrong-type"}},
                                     &error));
        auto missing = line("missing-root", {leaf("unknown", "absent")});
        QVERIFY(registry.publishDefinitions("workspace", {root, missing}));
        QVERIFY(!registry.properties("missing-root", {}, {}, &error));
        QVERIFY(error.contains("absent"));
        auto cycle = line("cycle", {leaf("self", "cycle")});
        QVERIFY(!registry.publishDefinitions("workspace", {cycle}, &error));
        QVERIFY(error.contains("cycle"));
        QVERIFY(registry.properties("root", {}, {}, &error));
        QVERIFY(created.isEmpty());
    }

    void repeatedExpansionAndPayloadBounds()
    {
        ProcessorRegistry  registry;
        QList<QVariantMap> created;
        registerFixture(registry, created);
        QList<ProcessorRegistry::Definition> definitions;
        definitions.append(line("level0", {leaf("item", "fixture")}));
        for (int index = 1; index < 8; ++index)
        {
            const auto previous = "level" + QString::number(index - 1);
            definitions.append(
                line("level" + QString::number(index), {leaf("left", previous), leaf("right", previous)}));
        }
        QString error;
        QVERIFY(registry.publishDefinitions("workspace", definitions, &error));
        QVERIFY(registry.properties("level5", {}, {}, &error));
        QVERIFY(!registry.properties("level6", {}, {}, &error));
        QVERIFY(error.contains("256"));
        QVariantMap deep;
        for (int index = 0; index < 66; ++index)
        {
            deep = {
                {"child", deep}
            };
        }
        QVERIFY(!registry.properties("fixture", deep, {}, &error));
        QVERIFY(error.contains("bounds"));
        QVERIFY(!registry.properties("fixture",
                                     {
                                         {"opaque", QString(4 * 1024 * 1024, 'x')}
        },
                                     {},
                                     &error));
        QVERIFY(error.contains("bounds"));
        QVERIFY(created.isEmpty());
    }
};
QTEST_GUILESS_MAIN(ProcessorPropertiesTests)
#include "ProcessorPropertiesTests.moc"
