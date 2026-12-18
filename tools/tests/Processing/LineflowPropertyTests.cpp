#include <QFontDatabase>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QtTest>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <Termaster/Lineflow.h>
#include <stdexcept>

namespace lf = termaster::lineflow;
namespace
{
int constructions = 0;
class Fixture final : public lf::Processor
{
public:
    Fixture()
    {
        ++constructions;
    }
    static void describe(lf::NodeType<Fixture>& node)
    {
        node.id("test.properties").name("Property fixture");
        node.input("in", &Fixture::process).returns(&Fixture::out);
        node.output("out", &Fixture::out);
        node.property("mode", &Fixture::mode)
            .title("Mode")
            .defaultValue("fixed")
            .choices({"fixed", "other"})
            .group("Format");
        node.property("prefix", &Fixture::prefix)
            .title("Prefix")
            .defaultValue("RX: ")
            .maxLength(32)
            .group("Format")
            .when(&Fixture::mode, "fixed");
        node.property("count", &Fixture::count).title("Count").defaultValue(10).range(1, 100).step(1).group("Format");
        node.property("enabled", &Fixture::enabled).title("Enabled").defaultValue(true);
        node.property("ratio", &Fixture::ratio).title("Ratio").defaultValue(0.5).range(0.0, 1.0);
        node.property("limit", &Fixture::limit).title("Limit").defaultValue(qint64(100)).range(1, 1000);
        node.property("path", &Fixture::path).title("Path").defaultValue("relative.txt");
    }

private:
    lf::Output           out;
    QString              mode;
    QString              prefix;
    int                  count;
    bool                 enabled;
    double               ratio;
    lf::Property<qint64> limit;
    lf::Path             path;
    QByteArray           process(QByteArray data)
    {
        return data;
    }
};
class InvalidDefault final : public lf::Processor
{
public:
    static void describe(lf::NodeType<InvalidDefault>& node)
    {
        node.id("test.invalid-default").name("Invalid default");
        node.input("in", &InvalidDefault::process).returns(&InvalidDefault::out);
        node.output("out", &InvalidDefault::out);
        node.property("count", &InvalidDefault::count).defaultValue(101).range(1, 100);
    }

private:
    int        count;
    lf::Output out;
    QByteArray process(QByteArray data)
    {
        return data;
    }
};
} // namespace
class LineflowPropertyTests final : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
#ifdef Q_OS_WIN
        if (QFontDatabase::families().isEmpty())
        {
            const auto root = qEnvironmentVariable("SystemRoot");
            QVERIFY(QFontDatabase::addApplicationFont(root + "/Fonts/arial.ttf") >= 0);
        }
#endif
    }
    void schemaAndGeneratedFormKeepDrafts()
    {
        lf::Registry registry;
        registry.add<Fixture>();
        const auto type     = registry.types().first();
        auto       schema   = std::make_shared<const SettingsSchema>(type.settingsSchema);
        const auto defaults = schema->withDefaults(type.defaults);
        QVERIFY(schema->validate(defaults).isEmpty());
        QCOMPARE(defaults.value("count").toInt(), 10);
        QCOMPARE(defaults.value("ratio").toDouble(), 0.5);
        QCOMPARE(defaults.value("path").toString(), QString("relative.txt"));
        QCOMPARE(schema->field("prefix")->title, QString("Prefix"));
        QVERIFY(!schema->groups().isEmpty());
        QCOMPARE(constructions, 0);

        Settings               settings(QString {});
        SettingsFormModel      model(schema, settings.node(""));
        SettingsWidgetRegistry widgets;
        SettingsFormWidget     form(model, widgets);
        form.resize(740, 650);
        form.show();
        QCoreApplication::processEvents();
        QVERIFY(form.visibleFields().contains("prefix"));
        QVERIFY(form.editor("count"));
        auto* count = form.editor("count")->findChild<QSpinBox*>();
        QVERIFY(count);
        count->setValue(37);
        QCOMPARE(model.value("count").toInt(), 37);
        QVERIFY(!settings.node("").contains("count"));
        QVERIFY(model.isDirty());
        model.setValue("mode", "other");
        QCoreApplication::processEvents();
        QVERIFY(!form.visibleFields().contains("prefix"));
        model.setValue("mode", "fixed");
        QCoreApplication::processEvents();
        QVERIFY(form.visibleFields().contains("prefix"));
        QCOMPARE(model.value("count").toInt(), 37);
        bool format = false;
        for (auto* group : form.findChildren<QGroupBox*>())
        {
            format |= group->title() == "Format";
        }
        QVERIFY(format);
        bool prefixLabel = false;
        for (auto* label : form.findChildren<QLabel*>())
        {
            prefixLabel |= label->text().contains("Prefix");
        }
        QVERIFY(prefixLabel);
        const auto capture = qEnvironmentVariable("TERMASTER_SDK_CAPTURE");
        if (!capture.isEmpty())
        {
            QVERIFY(form.grab().save(capture));
        }
        QCOMPARE(constructions, 0);
    }
    void typedAssignmentsAreIsolated()
    {
        struct Values
        {
            enum class Mode
            {
                Text,
                Binary
            };
            Mode              mode;
            lf::Property<int> count;
            lf::Path          path;
            QString           prefix;
        };
        lf::Properties<Values> plan;
        plan.add("mode", &Values::mode)
            .values({
                {  "text",   Values::Mode::Text},
                {"binary", Values::Mode::Binary}
        })
            .defaultValue("text");
        plan.add("count", &Values::count).defaultValue(3).range(0, 10);
        plan.add("path", &Values::path).defaultValue("capture.bin");
        plan.add("prefix", &Values::prefix).defaultValue("").maxLength(1);
        const auto directory = QDir::tempPath();
        Values     first {};
        Values     second {};
        for (const auto& set : plan.prepare(
                 {
                     {  "mode",                              "binary"},
                     { "count",                                     7},
                     {"prefix", QString::fromUtf8("\xf0\x9f\x8c\x90")}
        },
                 directory))
        {
            set(first);
        }
        for (const auto& set : plan.prepare({}, directory))
        {
            set(second);
        }
        QCOMPARE(first.mode, Values::Mode::Binary);
        QCOMPARE(first.count.value(), 7);
        QCOMPARE(second.mode, Values::Mode::Text);
        QCOMPARE(second.count.value(), 3);
        QCOMPARE(first.path.value(), QDir(directory).absoluteFilePath("capture.bin"));
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                                 plan.prepare(
                                     {
                                         {"mode", "missing"}
        },
                                     directory));
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                                 plan.prepare(
                                     {
                                         {"count", true}
        },
                                     directory));
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                                 plan.prepare(
                                     {
                                         {"prefix", "ab"}
        },
                                     directory));
    }

    void invalidDefaultsNeverPublish()
    {
        lf::Registry registry;
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.add<InvalidDefault>());
        QVERIFY(registry.types().isEmpty());
        QCOMPARE(constructions, 0);
    }
};
QTEST_MAIN(LineflowPropertyTests)
#include "LineflowPropertyTests.moc"
