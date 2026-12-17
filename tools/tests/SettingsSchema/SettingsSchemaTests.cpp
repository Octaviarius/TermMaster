#include "../SettingsVariantFixture.h"

#include <QtTest>
#include <Termaster/Core/SettingsOverlay.h>
#include <Termaster/Core/SettingsRegistry.h>
#include <Termaster/Core/SettingsSchema.h>
#include <limits>
#include <stdexcept>

namespace
{
QByteArray descriptor(const QByteArray& content)
{
    QByteArray bytes("version: 1\ntype: termaster.settings-schema\ndescription: Test form\ncontent:\n");
    for (const auto& line : content.split('\n'))
    {
        bytes += "  " + line + '\n';
    }
    return bytes;
}
} // namespace

class SettingsSchemaTests : public QObject
{
    Q_OBJECT
private:
    static QList<QByteArray> _published(QFile& source)
    {
        QList<QByteArray> examples;
        const auto        text  = source.readAll();
        qsizetype         start = 0;
        while ((start = text.indexOf("```yaml\n", start)) >= 0)
        {
            start          += 8;
            const auto end  = text.indexOf("\n```", start);
            if (end <= start)
            {
                return {};
            }
            examples.append(text.mid(start, end - start));
            start = end;
        }
        return examples;
    }

private slots:
    void publishedForms()
    {
        QFile source(QFINDTESTDATA("../../../docs/settings-forms.md"));
        QVERIFY(source.open(QIODevice::ReadOnly | QIODevice::Text));
        const auto examples = _published(source);
        QCOMPARE(examples.size(), 2);
        const SettingsSchema serial(examples.first());
        QVERIFY(serial.validate(serial.withDefaults()).isEmpty());
        QVERIFY(!serial
                     .validate({
                         {"baudRate", 1}
        })
                     .isEmpty());

        const SettingsSchema packet(examples.last());
        const auto           values = packet.withDefaults({
            {"encoding", "varint"}
        });
        QVERIFY(packet.validate(values).isEmpty());
        QCOMPARE(values.value("maxBytes").toInt(), 5);
        QVERIFY(!values.contains("width"));
    }

    void publishedLayouts()
    {
        using Scope = SettingsLayout::Scope;
        QFile source(QFINDTESTDATA("../../../docs/settings-layout.md"));
        QVERIFY(source.open(QIODevice::ReadOnly | QIODevice::Text));
        const auto examples = _published(source);
        QCOMPARE(examples.size(), 5);
        const SettingsLayout layout(examples[0]);
        QCOMPARE(layout.categories().size(), 5);
        QCOMPARE(layout.windows().size(), 4);
        QVERIFY(layout.windows().value(Scope::Terminal).connectionForCurrentType);
        QCOMPARE(layout.windows().value(Scope::Terminal).categoryOrder.value("connections"), 5);

        const SettingsSchema serial(examples[1]);
        QVERIFY(serial.page());
        QCOMPARE(serial.page()->terminalType, "serial");
        QCOMPARE(serial.page()->icon, "cable");
        QCOMPARE(serial.field("portName")->scopes, SettingsLayout::Scopes(Scope::Terminal));
        const SettingsSchema speeds(examples[2]);
        QCOMPARE(speeds.page()->target, serial.page()->id);
        QVERIFY(speeds.field("baudRates"));
        QCOMPARE(speeds.field("baudRates")->widget, "integerTags");
        QCOMPARE(speeds.page()->scopes, SettingsLayout::Scopes(Scope::Workspace));
        const SettingsSchema monitoring(examples[3]);
        QCOMPARE(monitoring.page()->category, serial.page()->category);
        const SettingsSchema rows(examples[4]);
        QCOMPARE(rows.groups().size(), 1);
        QCOMPARE(rows.field("showRate")->group, "communication");

        SettingsRegistry registry("app");
        registry.registerLayout("app", layout);
        const auto add = [&](int example, const QString& owner, const QString& node) {
            registry.registerSchema(owner, std::make_shared<const SettingsSchema>(examples.at(example)), {owner, node});
        };
        add(4, "monitor", "plugins/monitor");
        add(3, "monitor", "plugins/monitor");
        add(2, "serial", "workspace");
        add(1, "serial", "terminal/serial");

        const auto catalog = registry.resolve();
        QVERIFY(catalog.diagnostics.isEmpty());
        const auto workspace = catalog.project({Scope::Workspace});
        const auto serialId  = serial.page()->id;
        QVERIFY(workspace.searchText.value(serialId).contains("baudRates"));
        QVERIFY(!workspace.searchText.value(serialId).contains("portName"));
        const auto terminal = catalog.project({Scope::Terminal, "serial"});
        QCOMPARE(terminal.selectedPage, serialId);
        QVERIFY(terminal.searchText.value(serialId).contains("showRate"));
        QVERIFY(!terminal.searchText.value(serialId).contains("baudRates"));
        const auto socket = catalog.project({Scope::Terminal, "socket"});
        QCOMPARE(socket.searchText.keys(), QStringList {monitoring.page()->id});
    }

    void navigationAnnotations()
    {
        const SettingsSchema form(descriptor("type: object\nproperties: {a: {type: string, x-group: implicit}}"));
        QVERIFY(!form.page());
        QCOMPARE(form.groups().first().id, "implicit");

        const SettingsSchema page(
            descriptor("type: object\ntitle: Test\nx-page: {id: test, category: x, scopes: [session], after: y}\n"
                       "x-groups: [{id: first, before: second}]\nproperties: {a: {type: string, x-before: b}}"));
        QCOMPARE(page.page()->anchor.after, "y");
        QCOMPARE(page.groups().first().anchor.before, "second");
        QCOMPARE(page.fields().first().anchor.before, "b");
    }

    void invalidNavigation()
    {
        const QByteArray prefix = "version: 1\ntype: termaster.settings-layout\ndescription: Fixture\ncontent: ";
        for (const auto* value : {"{}",
                                  "{categories: [{id: x, title: X, order: 0.1}]}",
                                  "{categories: [{id: x, title: X}, {id: x, title: X}]}",
                                  "{windows: {session: {title: Test, initial: {connection-for-current-type: true}}}}",
                                  "{windows: {bad: {title: Test}}}",
                                  "{categories: &a [*a]}"})
        {
            QVERIFY_THROWS_EXCEPTION(std::invalid_argument, SettingsLayout {prefix + value});
        }
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, SettingsLayout {QByteArray(4 * 1024 * 1024 + 1, ' ')});
        for (const auto* value : {"{}",
                                  "{id: x, target: x}",
                                  "{target: x, icon: a}",
                                  "{target: ''}",
                                  "{id: x, category: c}",
                                  "{id: x, category: c, scopes: []}",
                                  "{target: x, scopes: [session, session]}",
                                  "{target: x, scopes: [other]}",
                                  "{id: x, category: c, scopes: [terminal], before: a, after: b}"})
        {
            const auto yaml = descriptor(QByteArray("type: object\ntitle: Test\nx-page: ") + value);
            QVERIFY_THROWS_EXCEPTION(std::invalid_argument, SettingsSchema {yaml});
        }
        for (const auto* field : {"x-scopes: [terminal]", "x-after: x, x-before: y", "x-scopes: workspace"})
        {
            const auto yaml = descriptor(
                QByteArray("type: object\nx-page: {target: p, scopes: [session]}\nproperties: {a: {type: string, ")
                + field + "}}");
            QVERIFY_THROWS_EXCEPTION(std::invalid_argument, SettingsSchema {yaml});
        }
    }

    void scopedRuntimeProjections()
    {
        Settings        defaults(QString {});
        Settings        local(QString {});
        SettingsOverlay view(defaults.node(""), local.node(""));
        auto&           service = view.configuration();
        QVERIFY(defaults.setValue("transport/future", true));
        QVERIFY(local.setValue("extra", 3));
        const auto type = [](int rate) {
            return std::make_shared<SettingsSchema>(descriptor(
                "type: object\nproperties:\n  rate: {type: integer, x-settings-path: transport/rate, default: "
                + QByteArray::number(rate) + "}"));
        };

        auto       first   = type(9600);
        const auto second  = type(115200);
        const auto initial = service.snapshot(first, {"transport"});
        QCOMPARE(initial.value("transport").toMap().value("rate").toInt(), 9600);
        QVERIFY(initial.value("transport").toMap().value("future").toBool());
        QVERIFY(!initial.contains("extra"));
        QCOMPARE(service.snapshot(first).value("extra").toInt(), 3);
        std::weak_ptr<SettingsSchema> lease = first;
        first.reset();
        QVERIFY(lease.expired());
        QCOMPARE(service.document(second).value("rate").toInt(), 115200);
        QVERIFY(defaults.setValue("transport/rate", 300));
        QCOMPARE(service.document(second).value("rate").toInt(), 300);
        QVERIFY(view.setValue("transport/rate", 600));
        QCOMPARE(service.snapshot(second).value("transport").toMap().value("rate").toInt(), 600);
        QCOMPARE(initial.value("transport").toMap().value("rate").toInt(), 9600);

        const auto variants = std::make_shared<SettingsSchema>(settingsVariantFixture());
        QVERIFY(view.setValue("width", 7));
        QCOMPARE(service.snapshot(variants).value("width").toInt(), 7);
        QVERIFY(defaults.setValue("encoding", "varint"));
        const auto switched = service.snapshot(variants);
        QVERIFY(!switched.contains("width"));
        QCOMPARE(switched.value("maxBytes").toInt(), 5);
        QCOMPARE(view.value("width").toInt(), 7);
        QVERIFY(variants->validate(service.document(variants)).isEmpty());
    }

    void discriminatedVariants()
    {
        SettingsSchema schema(settingsVariantFixture());
        QCOMPARE(schema.discriminator(), QString("encoding"));
        const auto fixed = schema.withDefaults();
        QCOMPARE(fixed.value("encoding").toString(), QString("fixed"));
        QVERIFY(fixed.contains("label") && fixed.contains("width") && fixed.contains("options"));
        QVERIFY(!fixed.contains("maxBytes"));
        QVERIFY(schema.validate(fixed).isEmpty());
        const auto variable = schema.withDefaults({
            {"encoding", "varint"}
        });
        QCOMPARE(variable.value("maxBytes").toInt(), 5);
        QVERIFY(!variable.contains("width") && !variable.contains("options"));
        QVERIFY(schema.validate(variable).isEmpty());
        auto invalid = variable;
        invalid.insert("width", 2);
        QVERIFY(!schema.validate(invalid).isEmpty()); // Original closed branch remains authoritative.
        const auto projected = schema.activeValues(invalid);
        QCOMPARE(projected, variable);
        invalid.insert("future", 42);
        QCOMPARE(schema.activeValues(invalid).value("future").toInt(), 42);
        QVERIFY(!schema
                     .validate(schema.withDefaults({
                         {"encoding", "future"}
        }))
                     .isEmpty());

        SettingsSchema propertyless(descriptor(R"(type: object
oneOf:
  - title: Fixed
    required: [encoding, width]
    properties:
      encoding: {const: fixed}
      width: {type: integer, default: 2}
  - title: Varint
    required: [encoding, maxBytes]
    properties:
      encoding: {const: varint}
      maxBytes: {type: integer, default: 5}
)"));
        QVERIFY(propertyless.validate(propertyless.withDefaults()).isEmpty());
        QCOMPARE(propertyless.fields().size(), 3);
    }

    void variantBranchReferencesAndGroups()
    {
        SettingsSchema schema(descriptor(R"(type: object
definitions:
  first:
    title: First
    x-groups: [{id: connection, title: Connection, order: 1}]
    required: [kind]
    properties:
      kind: {const: first}
      firstValue: {type: integer, default: 1, x-group: connection}
  second:
    title: Second
    x-groups: [{id: connection, title: Connection, order: 1}]
    required: [kind]
    properties:
      kind: {const: second}
      secondValue: {type: string, default: ok, x-group: connection}
oneOf: [{$ref: '#/definitions/first'}, {$ref: '#/definitions/second'}]
)"));
        QCOMPARE(schema.groups().size(), 1);
        QCOMPARE(schema.groups().first().title, QString("Connection"));
        QVERIFY(schema
                    .validate(schema.withDefaults({
                        {"kind", "second"}
        }))
                    .isEmpty());
        auto conflicting = settingsVariantFixture();
        conflicting.replace("- title: Variable width",
                            "- title: Variable width\n      x-groups: [{id: format, title: Different, order: 0}]");
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, SettingsSchema {conflicting});
    }

    void rejectedVariantLayouts()
    {
        const QList<QByteArray> invalid {
            "type: object\nanyOf: [{properties: {extra: {type: string}}}]",
            "type: object\nif: {properties: {mode: {const: fixed}}}\nthen: {properties: {extra: {type: string}}}",
            "type: object\noneOf: [{properties: {extra: {type: string}}}, {properties: {other: {type: string}}}]",
            "type: object\noneOf: [{required: [mode], properties: {mode: {const: 1}, a: {type: string}}}, {required: [mode], properties: {mode: {const: 2}}}]",
            "type: object\noneOf: [{required: [mode], properties: {mode: {const: same}, a: {type: string}}}, {required: [mode], properties: {mode: {const: same}}}]",
            "type: object\noneOf: [{required: [mode], properties: {mode: {const: a}, shared: {type: string}}}, {required: [mode], properties: {mode: {const: b}, shared: {type: integer}}}]",
            "type: object\nadditionalProperties: false\noneOf: [{required: [mode], properties: {mode: {const: a}}}, {required: [mode], properties: {mode: {const: b}}}]",
            "type: object\noneOf: [{allOf: [{properties: {extra: {type: string}}}]}]"};
        for (const auto& content : invalid)
        {
            QVERIFY_EXCEPTION_THROWN(SettingsSchema {descriptor(content)}, std::invalid_argument);
        }
        // Existing flat forms retain combinators that constrain already declared fields.
        SettingsSchema flat(descriptor(
            "type: object\nproperties: {value: {type: integer}}\noneOf: [{properties: {value: {minimum: 1}}}, {properties: {value: {maximum: -1}}}]"));
        QVERIFY(flat.discriminator().isEmpty());
        QVERIFY(flat.validate({
                                  {"value", 2}
        })
                    .isEmpty());
        QVERIFY(!flat.validate({
                                   {"value", 0}
        })
                     .isEmpty());
    }

    void typedValues()
    {
        auto value = SettingsSchema::parseValue("{number: 17, text: '17', flag: true, nullValue: null, real: 1.5}")
                         .toMap();
        QCOMPARE(value.value("number").typeId(), QMetaType::LongLong);
        QCOMPARE(value.value("text").typeId(), QMetaType::QString);
        QCOMPARE(value.value("flag").typeId(), QMetaType::Bool);
        QVERIFY(!value.value("nullValue").isValid());
        QCOMPARE(value.value("real").typeId(), QMetaType::Double);
        QCOMPARE(SettingsSchema::parseValue("18446744073709551615").toULongLong(), std::numeric_limits<quint64>::max());
        QCOMPARE(SettingsSchema::parseValue("9007199254740993").toLongLong(), qint64(9007199254740993LL));
        QCOMPARE(SettingsSchema::parseValue(SettingsSchema::serializeValue(value)).toMap(), value);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema::parseValue("18446744073709551616"), std::invalid_argument);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema::parseValue("{a: 1, a: 2}"), std::invalid_argument);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema::parseValue("---\n1\n---\n2"), std::invalid_argument);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema::parseValue("&self [*self]"), std::invalid_argument);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema::parseValue(QByteArray(70, '[') + "0" + QByteArray(70, ']')),
                                 std::invalid_argument);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema::parseValue(QByteArray(4 * 1024 * 1024 + 1, 'a')),
                                 std::invalid_argument);
    }

    void annotationsAndReferences()
    {
        SettingsSchema schema(descriptor(R"(type: object
required: [port]
additionalProperties: false
x-groups: [{id: connection, title: Connection, order: 2}]
definitions:
  port: {type: integer, minimum: 1, maximum: 65535, default: 22}
properties:
  port:
    $ref: '#/definitions/port'
    title: Port
    x-settings-path: transport/port
    x-group: connection
    x-widget: integer
    x-order: 1
    x-widget-options: {suffix: ' baud'}
  label: {type: string, readOnly: true, x-group: connection, x-order: 2}
)"));
        QCOMPARE(schema.fields().size(), 2);
        QCOMPARE(schema.fields().front().key, "port");
        QCOMPARE(schema.fields().front().settingsPath, "transport/port");
        QVERIFY(schema.fields().front().required);
        QVERIFY(schema.fields().front().hasDefault);
        QCOMPARE(schema.fields().front().defaultValue.toInt(), 22);
        QCOMPARE(schema.fields().front().presentation.value("suffix").toString(), " baud");
        QCOMPARE(schema.groups().front().title, "Connection");
        QVERIFY(schema
                    .validate({
                        {"port", 22}
        })
                    .isEmpty());
        QVERIFY(!schema
                     .validate({
                         {"port", "22"}
        })
                     .isEmpty());
        QVERIFY(!schema
                     .validate({
                         {"port", 0}
        })
                     .isEmpty());
        QVERIFY(!schema.validate({}).isEmpty());
        const auto errors = schema.validate({
            {"port", "password-secret-value"}
        });
        QVERIFY(!errors.isEmpty());
        for (const auto& error : errors)
        {
            QVERIFY(!error.message.contains("password-secret-value"));
            QVERIFY(error.path.isEmpty() || error.path.startsWith('/'));
        }
    }

    void exactIntegersAndLimits()
    {
        SettingsSchema schema(descriptor("type: object\nproperties:\n  n: {type: integer, const: 9007199254740991}\n"));
        QVERIFY(schema
                    .validate({
                        {"n", qint64(9007199254740991LL)}
        })
                    .isEmpty());
        QVERIFY(!schema
                     .validate({
                         {"n", qint64(9007199254740992LL)}
        })
                     .isEmpty());
        QVERIFY(!schema
                     .validate({
                         {"n", qint64(9007199254740993LL)}
        })
                     .isEmpty());
        QVERIFY(!schema
                     .validate({
                         {"n", double(9007199254740992.0)}
        })
                     .isEmpty());
        QVERIFY(!schema
                     .validate({
                         {"n", std::numeric_limits<quint64>::max()}
        })
                     .isEmpty());
        QVERIFY_EXCEPTION_THROWN(SettingsSchema(descriptor("type: object\nproperties: {n: {const: 9007199254740993}}")),
                                 std::invalid_argument);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema(
                                     descriptor("type: object\nproperties: {n: {enum: [9007199254740993]}}")),
                                 std::invalid_argument);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema(
                                     descriptor("type: object\nproperties: {n: {const: 9007199254740992.0}}")),
                                 std::invalid_argument);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema(
                                     descriptor("type: object\nproperties: {n: {maximum: 18446744073709551615}}")),
                                 std::invalid_argument);
    }

    void arithmeticPrecisionLimits()
    {
        SettingsSchema schema(descriptor("type: object\nproperties: {n: {type: integer, maximum: 9007199254740991}}"));
        QVERIFY(schema
                    .validate({
                        {"n", qint64(9007199254740991LL)}
        })
                    .isEmpty());
        QVERIFY(!schema
                     .validate({
                         {"n", qint64(9007199254740992LL)}
        })
                     .isEmpty());
        QVERIFY(!schema
                     .validate({
                         {"n", qint64(9007199254740993LL)}
        })
                     .isEmpty());
        QVERIFY_EXCEPTION_THROWN(SettingsSchema(
                                     descriptor("type: object\nproperties: {n: {maximum: 9007199254740992}}")),
                                 std::invalid_argument);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema(
                                     descriptor("type: object\nproperties: {n: {minimum: -9007199254740992}}")),
                                 std::invalid_argument);
    }

    void invalidDescriptors_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::newRow("wrong keyword type")
            << QByteArray("type: object\nproperties: {n: {type: integer, minimum: bad}}");
        QTest::newRow("bad annotation") << QByteArray("type: object\nproperties: {n: {type: string, x-widget: 2}}");
        QTest::newRow("nested ui rejected")
            << QByteArray("type: object\nproperties: {n: {type: string, x-ui: {widget: text}}}");
        QTest::newRow("bad widget options")
            << QByteArray("type: object\nproperties: {n: {type: string, x-widget-options: text}}");
        QTest::newRow("bad order") << QByteArray("type: object\nproperties: {n: {type: string, x-order: 0.5}}");
        QTest::newRow("external ref") << QByteArray(
            "type: object\nproperties: {n: {$ref: 'https://example.invalid/schema'}}");
        QTest::newRow("cycle") << QByteArray(
            "type: object\ndefinitions: {n: {$ref: '#/definitions/n'}}\nproperties: {n: {$ref: '#/definitions/n'}}");
        QTest::newRow("ancestor cycle") << QByteArray("type: object\nproperties: {n: {$ref: '#'}}");
        QTest::newRow("path collision") << QByteArray(
            "type: object\nproperties: {a: {x-settings-path: branch}, b: {x-settings-path: branch-other}, c: {x-settings-path: branch/child}}");
        QTest::newRow("duplicate path") << QByteArray(
            "type: object\nproperties: {a: {x-settings-path: branch}, b: {x-settings-path: branch}}");
        QTest::newRow("invalid path") << QByteArray("type: object\nproperties: {a: {x-settings-path: '../branch'}}");
    }

    void invalidDescriptors()
    {
        QFETCH(QByteArray, content);
        QVERIFY_EXCEPTION_THROWN(SettingsSchema(descriptor(content)), std::invalid_argument);
    }
};

QTEST_GUILESS_MAIN(SettingsSchemaTests)
#include "SettingsSchemaTests.moc"
