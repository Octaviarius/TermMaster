#include <QtTest>
#include <Termaster/Lineflow.h>
#include <stdexcept>

namespace lf = termaster::lineflow;
namespace
{
int constructions = 0;
class Prefix final : public lf::Processor
{
public:
    Prefix()
    {
        ++constructions;
    }
    static void describe(lf::NodeType<Prefix>& node)
    {
        node.id("test.prefix")
            .name("Prefix")
            .group("Text")
            .description("Prefix packets")
            .documentation("## Usage\nPreserve payload bytes.")
            .related({"test.reverse", "test.reverse", "test.prefix"})
            .help("guide.prefix");
        node.input("incoming", &Prefix::process).title("Incoming").returns(&Prefix::outgoing);
        node.output("outgoing", &Prefix::outgoing).title("Outgoing");
    }

private:
    lf::Output outgoing;
    QByteArray process(QByteArray data)
    {
        return "prefix" + data;
    }
};
class Reverse final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Reverse>& node)
    {
        node.id("test.reverse").name("Reverse");
        node.input("tx", &Reverse::process).flow(lf::Flow::Tx).title("TX input").returns(&Reverse::rx);
        node.input("rx", &Reverse::process).flow(lf::Flow::Rx).title("RX input").returns(&Reverse::tx);
        node.output("tx_out", &Reverse::tx).flow(lf::Flow::Tx).title("TX output");
        node.output("rx_out", &Reverse::rx).flow(lf::Flow::Rx).title("RX output");
    }

private:
    lf::Output rx;
    lf::Output tx;
    QByteArray process(QByteArray data)
    {
        return data;
    }
};
template <int Fault>
class Invalid final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Invalid>& node)
    {
        node.id("test.invalid").name("Invalid");
        node.input("in", &Invalid::process).returns(&Invalid::out);
        if constexpr (Fault != 0 && Fault != 5)
        {
            node.output("out", &Invalid::out);
        }
        if constexpr (Fault == 1)
        {
            node.output("out", &Invalid::other);
        }
        if constexpr (Fault == 2)
        {
            node.output("second", &Invalid::out);
        }
        if constexpr (Fault == 3)
        {
            node.output("second", &Invalid::other);
        }
        if constexpr (Fault == 4)
        {
            node.input("second", &Invalid::process).flow(lf::Flow::Rx);
            node.output("second_out", &Invalid::other).flow(lf::Flow::Rx);
        }
        if constexpr (Fault == 5)
        {
            node.output("out", &Invalid::out).title(" ");
        }
    }

private:
    lf::Output out;
    lf::Output other;
    QByteArray process(QByteArray data)
    {
        return data;
    }
};
class Base : public lf::Processor
{
public:
    lf::Output output;
    QByteArray convert(QByteArray data) const
    {
        return data;
    }
};
class Inherited final : public Base
{
public:
    static void describe(lf::NodeType<Inherited>& node)
    {
        node.id("test.inherited").name("Inherited");
        node.input("from_device", &Inherited::convert).returns(&Inherited::output);
        node.output("to_user", &Inherited::output);
    }
};
class FileDocumented final : public lf::Processor
{
public:
    static void describe(lf::NodeType<FileDocumented>& node)
    {
        node.id("test.file").name("File documented").documentationFile("Help/Node.md");
        node.input("in", [](QByteArray data) { return data; }).returns(&FileDocumented::_out);
        node.output("out", &FileDocumented::_out);
    }

private:
    lf::Output _out;
};
class Lambda final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Lambda>& node)
    {
        node.id("test.lambda").name("Lambda");
        node.input("in", [](QByteArray data) { return data; }).returns(&Lambda::out);
        node.output("out", &Lambda::out);
    }

private:
    lf::Output out;
};
} // namespace
class LineflowSdkTests final : public QObject
{
    Q_OBJECT
private slots:
    void fileDocumentationUsesExplicitRootAndOwnsSnapshot()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QVERIFY(QDir(directory.path()).mkpath("Help"));
        QFile file(directory.filePath("Help/Node.md"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("## Usage\nPacket data stays unchanged."),
                 qint64(QByteArray("## Usage\nPacket data stays unchanged.").size()));
        file.close();
        lf::Registry missingRoot;
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, missingRoot.add<FileDocumented>());
        QVERIFY(missingRoot.types().isEmpty());
        lf::Registry registry({}, directory.path());
        registry.add<FileDocumented>();
        QVERIFY(file.remove());
        const auto content = registry.types().first().editor.value("documentation").toMap().value("content").toMap();
        QCOMPARE(content.value("body").toString(), QString("## Usage\nPacket data stays unchanged."));
        lf::Registry missingFile({}, directory.path());
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, missingFile.add<FileDocumented>());
        QVERIFY(missingFile.types().isEmpty());
    }
    void metadataDoesNotConstructNodes()
    {
        lf::Registry registry;
        registry.add<Prefix>();
        QCOMPARE(constructions, 0);
        const auto types = registry.types();
        QCOMPARE(types.size(), 1);
        const auto type = types.first();
        QCOMPARE(type.id, QString("test.prefix"));
        QCOMPARE(type.title, QString("Prefix"));
        QCOMPARE(type.group, QString("Text"));
        const auto record = type.editor.value("documentation").toMap();
        QFile      golden(QFINDTESTDATA("../Help/NodeGolden.json"));
        QVERIFY(golden.open(QIODevice::ReadOnly));
        QCOMPARE(QJsonObject::fromVariantMap(record), QJsonDocument::fromJson(golden.readAll()).object());
        QCOMPARE(record.value("version").toInt(), 1);
        QCOMPARE(record.value("type").toString(), QString("termaster.node-documentation"));
        const auto content = record.value("content").toMap();
        QCOMPARE(content.value("body").toString(), QString("## Usage\nPreserve payload bytes."));
        QCOMPARE(content.value("related").toStringList(), QStringList {"test.reverse"});
        QCOMPARE(content.value("guide").toString(), QString("guide.prefix"));
        QCOMPARE(type.inputCount, 1);
        QCOMPARE(type.outputCount, 1);
        QCOMPARE(type.inputNames, QStringList {"Incoming"});
        QCOMPARE(type.outputNames, QStringList {"Outgoing"});
        registry.add<Lambda>();
        QCOMPARE(types.size(), 1);
        QCOMPARE(type.title, QString("Prefix"));
        QCOMPARE(constructions, 0);
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.add<Prefix>());
        QCOMPARE(registry.types().size(), 2);
    }
    void duplexSortsFlowsAndResolvesForwardReturns()
    {
        lf::Registry registry;
        registry.add<Reverse>();
        const auto type = registry.types().first();
        QCOMPARE(type.inputCount, 2);
        QCOMPARE(type.outputCount, 2);
        QCOMPARE(type.inputNames, QStringList({"RX input", "TX input"}));
        QCOMPARE(type.outputNames, QStringList({"RX output", "TX output"}));
    }
    void inheritedMethodsAndDerivedLabels()
    {
        lf::Registry registry;
        registry.add<Inherited>();
        const auto type = registry.types().first();
        QCOMPARE(type.inputNames, QStringList {"From device"});
        QCOMPARE(type.outputNames, QStringList {"To user"});
    }
    void rejectsInvalidDeclarationsAtomically()
    {
        lf::Registry registry;
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.add<Invalid<0>>());
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.add<Invalid<1>>());
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.add<Invalid<2>>());
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.add<Invalid<3>>());
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.add<Invalid<4>>());
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, registry.add<Invalid<5>>());
        QVERIFY(registry.types().isEmpty());
    }
};
QTEST_GUILESS_MAIN(LineflowSdkTests)
#include "LineflowSdkTests.moc"
