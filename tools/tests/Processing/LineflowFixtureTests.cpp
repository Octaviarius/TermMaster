#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>
#include <Termaster/Core/Processing/ProcessorRegistry.h>
#include <Termaster/Core/SettingsSchema.h>
#include <Termaster/Lineflow.h>
#include <stdexcept>

namespace lf = termaster::lineflow;

template <int Kind>
class FixtureNode final : public lf::Processor
{
public:
    static void describe(lf::NodeType<FixtureNode>& node)
    {
        node.id(QStringLiteral("fixture.node")).name(QStringLiteral("Fixture"));
        if constexpr (Kind == 2)
        {
            node.input("tx", &FixtureNode::transmit).flow(lf::Flow::Tx).returns(&FixtureNode::_tx);
            node.output("txout", &FixtureNode::_tx).flow(lf::Flow::Tx);
        }
        node.input(Kind == 2 ? "rx" : "incoming", &FixtureNode::receive).flow(lf::Flow::Rx).returns(&FixtureNode::_rx);
        node.output(Kind == 2 ? "rxout" : "outgoing", &FixtureNode::_rx).flow(lf::Flow::Rx);
    }

private:
    lf::Output _rx;
    lf::Output _tx;

    QList<QByteArray> receive(QByteArray data)
    {
        if constexpr (Kind == 1)
        {
            return {QByteArray("", 0), data, QByteArray::fromHex("00ff")};
        }
        else if constexpr (Kind == 2)
        {
            return {QByteArray("rx") + data};
        }
        else if constexpr (Kind == 3)
        {
            _rx(data);
            return {data};
        }
        else if constexpr (Kind == 4)
        {
            _rx(data);
            throw std::runtime_error("synthetic");
        }
        else
        {
            return {data};
        }
    }

    QByteArray transmit(QByteArray data)
    {
        return QByteArray("tx") + data;
    }
};

namespace
{
QString errorCategory(const QString& error)
{
    if (error.isEmpty())
    {
        return "none";
    }
    if (error.contains("Cannot return packets after explicit output"))
    {
        return "mixed-results";
    }
    if (error == "synthetic")
    {
        return "handler-exception";
    }
    return "unrecognized-native-error";
}
template <bool DuplicateFlow>
class InvalidDescription final : public lf::Processor
{
public:
    static void describe(lf::NodeType<InvalidDescription>& node)
    {
        node.id("fixture.invalid").name("Invalid fixture");
        if constexpr (DuplicateFlow)
        {
            node.input("rx", &InvalidDescription::process).flow(lf::Flow::Rx).returns(&InvalidDescription::_first);
            node.input("tx", &InvalidDescription::process).flow(lf::Flow::Rx).returns(&InvalidDescription::_second);
            node.output("rxout", &InvalidDescription::_first).flow(lf::Flow::Rx);
            node.output("txout", &InvalidDescription::_second).flow(lf::Flow::Tx);
        }
        else
        {
            node.input("incoming", static_cast<QByteArray (InvalidDescription::*)(QByteArray)>(nullptr))
                .returns(&InvalidDescription::_first);
            node.output("outgoing", &InvalidDescription::_first);
        }
    }

private:
    lf::Output _first;
    lf::Output _second;
    QByteArray process(QByteArray data)
    {
        return data;
    }
};
} // namespace

class LineflowFixtureTests final : public QObject
{
    Q_OBJECT

private slots:
    void sharedDescriptionsAndValidation()
    {
        QFile file(QFINDTESTDATA("../Python/SdkConformance.json"));
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
        const auto fixture      = QJsonDocument::fromJson(file.readAll()).object();
        const auto descriptions = fixture.value("descriptions").toObject();
        QCOMPARE(descriptions.size(), 2);
        for (auto it = descriptions.begin(); it != descriptions.end(); ++it)
        {
            lf::Registry registry;
            const bool   paired = it.key() == "paired";
            if (paired)
            {
                registry.add<FixtureNode<2>>();
            }
            else
            {
                QCOMPARE(it.key(), QString("identity"));
                registry.add<FixtureNode<0>>();
            }
            const auto type     = registry.types().first();
            const auto expected = it.value().toObject();
            QCOMPARE(type.inputCount, expected.value("inputs").toArray().size());
            QCOMPARE(type.outputCount, expected.value("outputs").toArray().size());
            const auto ports = [&](bool input) {
                QJsonArray        normalized;
                const auto        names = input ? type.inputNames : type.outputNames;
                const QStringList ids   = paired ? (input ? QStringList {"rx", "tx"} : QStringList {"rxout", "txout"}) :
                                                   (input ? QStringList {"incoming"} : QStringList {"outgoing"});
                for (int port = 0; port < names.size(); ++port)
                {
                    normalized.append(QJsonObject {
                        {   "id",               ids[port]},
                        {"title",             names[port]},
                        { "flow", port == 0 ? "rx" : "tx"},
                        { "type",                 "bytes"}
                    });
                }
                return normalized;
            };
            QCOMPARE(ports(true), expected.value("inputs").toArray());
            QCOMPARE(ports(false), expected.value("outputs").toArray());
            QCOMPARE(QJsonObject::fromVariantMap(type.defaults), expected.value("defaults").toObject());
            const auto schema = SettingsSchema::parseValue(type.settingsSchema).toMap().value("content").toMap();
            const auto expectedSchema = expected.value("schema").toObject();
            QCOMPARE(schema.value("type").toString(), expectedSchema.value("type").toString());
            QCOMPARE(QJsonObject::fromVariantMap(schema.value("properties").toMap()),
                     expectedSchema.value("properties").toObject());
            QCOMPARE(QJsonArray::fromVariantList(schema.value("required").toList()),
                     expectedSchema.value("required").toArray());
        }
        const auto validation = fixture.value("validation").toArray();
        QCOMPARE(validation.size(), 2);
        for (const auto& value : validation)
        {
            const auto   entry = value.toObject();
            lf::Registry registry;
            QString      category;
            try
            {
                if (entry.value("id") == "missing-handler")
                {
                    registry.add<InvalidDescription<false>>();
                }
                else if (entry.value("id") == "duplicate-flows")
                {
                    registry.add<InvalidDescription<true>>();
                }
                else
                {
                    QFAIL("Unknown frozen validation fixture");
                }
            }
            catch (const std::invalid_argument&)
            {
                category = "invalid-description";
            }
            QCOMPARE(category, entry.value("errorCategory").toString());
            QVERIFY(registry.types().isEmpty());
        }
    }

    void flippedOccurrence()
    {
        lf::Registry nodes;
        nodes.add<FixtureNode<2>>();
        ProcessorRegistry registry;
        registry.registerType("fixture", nodes.types().first());
        const QVariantMap entry {
            {         "name",         "pair"},
            {         "type", "fixture.node"},
            {         "lane",       "duplex"},
            {"configuration", QVariantMap {}},
            {      "flipped",           true}
        };
        const ProcessorRegistry::Definition definition {
            "reverse",
            "Reverse",
            "lineflow",
            {{"channels", 2}, {"nodes", QVariantList {entry}}},
            {},
            {},
            {},
            {}
        };
        QString error;
        QVERIFY2(registry.publishDefinitions("workspace", {definition}, &error), qPrintable(error));
        auto runtime = registry.create("reverse", {}, {}, &error);
        QVERIFY2(runtime, qPrintable(error));
        for (int port = 0; port < 2; ++port)
        {
            bool       done = false;
            QByteArray bytes;
            runtime->accept({"!", port},
                            {[&](auto output) {
                                 QCOMPARE(output.port, port);
                                 bytes += output.bytes;
                             },
                             [&](QString message) {
                                 QVERIFY2(message.isEmpty(), qPrintable(message));
                                 done = true;
                             }});
            QTRY_VERIFY(done);
            QCOMPARE(bytes, port ? QByteArray("rx!") : QByteArray("tx!"));
        }
    }

    void sharedPackets()
    {
        QFile file(QFINDTESTDATA("../Python/SdkConformance.json"));
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
        QJsonParseError parseError;
        const auto      document = QJsonDocument::fromJson(file.readAll(), &parseError);
        QCOMPARE(parseError.error, QJsonParseError::NoError);
        const auto cases = document.object().value("cases").toArray();
        QVERIFY(!cases.isEmpty());
        int checked = 0;
        for (const auto& value : cases)
        {
            const auto entry = value.toObject();
            const auto kind  = entry.value("node").toString();
            // Dynamic invalid Python packet types have no typed C++ equivalent.
            if (kind == "invalid-result")
            {
                continue;
            }
            lf::Registry registry;
            if (kind == "identity")
            {
                registry.add<FixtureNode<0>>();
            }
            else if (kind == "many")
            {
                registry.add<FixtureNode<1>>();
            }
            else if (kind == "paired")
            {
                registry.add<FixtureNode<2>>();
            }
            else if (kind == "mixed")
            {
                registry.add<FixtureNode<3>>();
            }
            else if (kind == "throw-after-emit")
            {
                registry.add<FixtureNode<4>>();
            }
            else
            {
                QFAIL("Unrecognized shared fixture kind");
            }

            QString error;
            auto    instance = registry.types().first().create({}, ::Processor::Limits {}, &error);
            QVERIFY2(instance, qPrintable(error));
            const auto             input = entry.value("input").toObject();
            const auto             bytes = QByteArray::fromHex(input.value("hex").toString().toLatin1());
            QJsonArray             packets;
            QJsonArray             order;
            bool                   completed = false;
            QString                failure;
            ::Processor::Callbacks callbacks;
            callbacks.output = [&](::Processor::Chunk chunk) {
                packets.append(QJsonObject {
                    {"port",                               chunk.port},
                    { "hex", QString::fromLatin1(chunk.bytes.toHex())}
                });
                order.append("output");
            };
            callbacks.completed = [&](QString message) {
                completed = true;
                failure   = message;
                order.append("done");
            };
            QCOMPARE(instance->accept({bytes, input.value("port").toInt()}, std::move(callbacks)),
                     ::Processor::AcceptResult::Accepted);
            QVERIFY(completed);
            const auto expected = entry.value("expected").toObject();
            QCOMPARE(packets, expected.value("packets").toArray());
            QCOMPARE(order, expected.value("completionOrder").toArray());
            QCOMPARE(errorCategory(failure), expected.value("errorCategory").toString());
            ++checked;
        }
        QCOMPARE(checked, 7);
    }
};

QTEST_GUILESS_MAIN(LineflowFixtureTests)
#include "LineflowFixtureTests.moc"
