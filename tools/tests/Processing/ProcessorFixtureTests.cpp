#include <QThread>
#include <QTimer>
#include <QtTest>
#include <Termaster/Core/Processing/ProcessorFixture.h>
#include <atomic>

namespace
{
QByteArray schema()
{
    return QByteArray(
        "version: 1\ntype: termaster.settings-schema\ndescription: Fixture\ncontent: {type: object, properties: {}}\n");
}

class Echo final : public Processor
{
public:
    explicit Echo(std::shared_ptr<std::atomic_int> destroyed) : _destroyed(std::move(destroyed))
    {
    }
    ~Echo() override
    {
        ++*_destroyed;
    }

    QVariantMap configuration() const override
    {
        return {};
    }
    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        callbacks.output(std::move(input));
        callbacks.completed({});
        return AcceptResult::Accepted;
    }
    void cancel(std::function<void()> done) override
    {
        QTimer::singleShot(0, this, [done = std::move(done)] {
            if (done)
            {
                done();
            }
        });
    }

private:
    std::shared_ptr<std::atomic_int> _destroyed;
};
} // namespace

class ProcessorFixtureTests final : public QObject
{
    Q_OBJECT

private slots:
    void failedCompositeRetiresChildrenBeforeWorkerExit()
    {
        ProcessorRegistry registry;
        auto              destroyed = std::make_shared<std::atomic_int>(0);
        auto              failures  = std::make_shared<std::atomic_int>(0);
        registry.registerType("native-owner",
                              {"echo", "Echo", schema(), [destroyed](const auto&, const auto&, QString*) {
                                   return std::make_unique<Echo>(destroyed);
                               }});
        registry.registerType("native-owner",
                              {"failure",
                               "Failure",
                               schema(),
                               [failures](const auto&, const auto&, QString* error) -> std::unique_ptr<Processor> {
                                   ++*failures;
                                   if (error)
                                   {
                                       *error = "Deliberate later factory failure";
                                   }
                                   return {};
                               }});
        ProcessorCatalog::Provider provider;
        provider.prepare = [](const auto&,
                              const auto&,
                              const ProcessorCatalog::Provider::References& references,
                              const auto&,
                              QString*) {
            return ProcessorCatalog::Type::Factory([references](const auto& configuration,
                                                                const auto& limits,
                                                                QString*    error) -> std::unique_ptr<Processor> {
                auto first = references.value("echo")(configuration, limits, error);
                if (!first)
                {
                    return {};
                }
                return references.value("failure")(configuration, limits, error);
            });
        };
        registry.registerProvider("provider-owner", "fixture", std::move(provider));
        ProcessorRegistry::Definition definition;
        definition.id             = "partial";
        definition.title          = "Partial composite";
        definition.kind           = "fixture";
        definition.settingsSchema = schema();
        definition.references     = {"echo", "failure"};
        QString error;
        QVERIFY2(registry.publishDefinitions("workspace", {definition}, &error), qPrintable(error));
        auto prepared = registry.prepare("partial", {}, {}, &error);
        QVERIFY2(prepared, qPrintable(error));
        QVERIFY(!registry.canRemoveOwner("provider-owner"));
        QVariantMap result;
        int         remaining = -1;
        auto        worker    = std::unique_ptr<QThread>(QThread::create([&] {
            result    = ProcessorFixture::run(prepared, {}, 0, QByteArray("x"), 1000, &error);
            remaining = prepared->activeInstancesOnCurrentThread();
        }));
        worker->start();
        QVERIFY(worker->wait(5000));
        QVERIFY(result.isEmpty());
        QVERIFY2(error.contains("Deliberate later factory failure"), qPrintable(error));
        QCOMPARE(failures->load(), 1);
        QCOMPARE(destroyed->load(), 1);
        QCOMPARE(remaining, 0);
        worker.reset();
        prepared.reset();
        QVERIFY2(registry.canRemoveOwner("provider-owner", &error), qPrintable(error));
        QVERIFY2(registry.removeOwner("provider-owner", &error), qPrintable(error));
        QVERIFY2(registry.canRemoveOwner("native-owner", &error), qPrintable(error));
        QVERIFY2(registry.removeOwner("native-owner", &error), qPrintable(error));
    }

    void preservesBinaryPacketsAndRetiresSuccessfulInstance()
    {
        ProcessorRegistry registry;
        auto              destroyed = std::make_shared<std::atomic_int>(0);
        registry.registerType("native-owner",
                              {"echo", "Echo", schema(), [destroyed](const auto&, const auto&, QString*) {
                                   return std::make_unique<Echo>(destroyed);
                               }});
        QString error;
        auto    prepared = registry.prepare("echo", {}, {}, &error);
        QVERIFY2(prepared, qPrintable(error));
        const auto  packet = QByteArray::fromHex("0041ff0080");
        QVariantMap result;
        auto        worker = std::unique_ptr<QThread>(
            QThread::create([&] { result = ProcessorFixture::run(prepared, {}, 0, packet, 1000, &error); }));
        worker->start();
        QVERIFY(worker->wait(5000));
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto outputs = result.value("outputs").toList();
        QCOMPARE(outputs.size(), 1);
        QCOMPARE(outputs.first().toMap().value("port").toInt(), 0);
        QCOMPARE(outputs.first().toMap().value("data").toByteArray(), packet);
        QCOMPARE(destroyed->load(), 1);
        worker.reset();
        prepared.reset();
        QVERIFY2(registry.removeOwner("native-owner", &error), qPrintable(error));
    }
};

QTEST_GUILESS_MAIN(ProcessorFixtureTests)
#include "ProcessorFixtureTests.moc"
