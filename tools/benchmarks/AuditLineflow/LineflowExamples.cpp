#include "Vectors.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPluginLoader>
#include <Termaster/Core/Plugin/HostedPlugin.h>
#include <Termaster/Core/Plugin/Plugin.h>
#include <Termaster/Core/Plugin/PluginHost.h>
#include <Termaster/Core/Processing/Processor.h>
#include <algorithm>
#include <cstdio>

// clang-format off
#include <windows.h>
#include <psapi.h>
// clang-format on

class ProcessorTestHost final : public QObject, public PluginHost, public ProcessorCatalog
{
public:
    QMap<QString, Type> types;

    void registerType(const QString&, Type type) override
    {
        const auto id = type.id;
        if (types.contains(id))
        {
            throw std::logic_error("duplicate example");
        }
        types.insert(id, std::move(type));
    }
    bool unregisterType(const QString&, const QString& id, QString*) override
    {
        return types.remove(id) == 1;
    }
    void registerProvider(const QString&, const QString&, Provider) override
    {
        throw std::logic_error("unexpected provider");
    }
    bool unregisterProvider(const QString&, const QString&, QString*) override
    {
        return false;
    }
    QVariantMap workspaceSettings() const override
    {
        return {};
    }
    void showMessage(const QString&) override
    {
    }
    QObject* context() override
    {
        return this;
    }
    void registerTerminalType(TerminalType) override
    {
    }
    bool unregisterTerminalType(const QString&, QString*) override
    {
        return true;
    }
    void registerAction(Action) override
    {
    }
    void unregisterAction(const QString&) override
    {
    }
    void registerEditor(const QString&, EditorFactory) override
    {
    }
    void unregisterEditor(const QString&) override
    {
    }
    void showCreateTerminal(const QString&) override
    {
    }
    SerialDevice* selectedDevice(const QString&) override
    {
        return nullptr;
    }
    bool canCreateTerminal() const override
    {
        return false;
    }
    bool connectionRequested(const QString&) const override
    {
        return false;
    }
    bool hasSelectedTerminal(const QString&) const override
    {
        return false;
    }
    void connectSelectedTerminal() override
    {
    }
    void disconnectSelectedTerminal() override
    {
    }
    void closeSelectedTerminal() override
    {
    }
    void clearSelectedTerminal() override
    {
    }
    void showSelectedTerminalSettings() override
    {
    }
    void refreshTerminalActions() override
    {
    }
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QJsonArray       rows;
    QPluginLoader    loader(QString::fromUtf8(VECTOR_PLUGIN));
    loader.setLoadHints({});
    ProcessorTestHost host;
    auto*             plugin = qobject_cast<Plugin*>(loader.instance());
    auto*             hosted = qobject_cast<HostedPlugin*>(loader.instance());
    if (!plugin || !hosted)
    {
        return 1;
    }
    hosted->setHost(&host);
    host.setProcessorCatalog(&host, plugin->info().id);
    QString error;
    if (!plugin->startup(&error))
    {
        return 2;
    }
    host.setProcessorCatalog(nullptr);
    const auto names = vectorNames();
    if (host.types.size() != names.size())
    {
        return 3;
    }
    for (int kind = 0; kind < names.size(); ++kind)
    {
        const auto type = host.types.value("examples." + names[kind].toLower());
        if (!type.create)
        {
            return 4;
        }
        const auto schema = QJsonDocument::fromJson(type.settingsSchema)
                                .object()["content"]
                                .toObject()["properties"]
                                .toObject();
        if (schema.size() != type.defaults.size())
        {
            return 50;
        }
        for (auto it = type.defaults.cbegin(); it != type.defaults.cend(); ++it)
        {
            if (schema[it.key()].toObject()["default"].toVariant() != it.value())
            {
                return 51;
            }
        }
        QVariantMap extra {
            {"future", QVariantMap {{"flag", true}}}
        };
        auto probe = type.create(extra, {}, &error);
        if (!probe)
        {
            return 52;
        }
        auto expectedConfig = type.defaults;
        expectedConfig.insert(extra);
        if (probe->configuration() != expectedConfig)
        {
            return 53;
        }
        probe->cancel({});
        probe.reset();
        if (kind == 7 || kind == 6)
        {
            const QString name = kind == 7 ? "prefix" : "check";
            if (type.create(
                    {
                        {name, 1}
            },
                    {},
                    &error)
                || !error.contains(name))
            {
                return 54;
            }
            if (kind == 7)
            {
                const auto prefix = QString::fromUtf8("😀").repeated(256);
                if (schema[name].toObject()["maxLength"].toInt() != 256)
                {
                    return 55;
                }
                auto limit = type.create(
                    {
                        {name, prefix}
                },
                    {},
                    &error);
                if (!limit || limit->configuration().value(name) != prefix)
                {
                    return 56;
                }
                limit->cancel({});
                if (type.create(
                        {
                            {name, prefix + "x"}
                },
                        {},
                        &error)
                    || !error.contains("maxLength"))
                {
                    return 57;
                }
            }
        }
        auto instance = type.create(kind == 7 ?
                                        QVariantMap {
                                            {"prefix", "Q:"}
        } :
                                        QVariantMap {},
                                    {},
                                    &error);
        if (!instance || type.inputCount != instance->inputCount() || type.outputCount != instance->outputCount())
        {
            return 5;
        }
        QByteArray              payload = kind == 5 ? QByteArray("\x03"
                                                                 "ab\0",
                                                                 4) :
                                                      QByteArray("abZ\0\n", 5);
        QList<Processor::Chunk> result;
        QString                 failure;
        int                     completions = 0;
        auto                    invoke      = [&](QByteArray data, int port = 0) {
            completions = 0;
            result.clear();
            failure.clear();
            return instance->accept({std::move(data), port},
                                    {[&](Processor::Chunk c) { result.append(std::move(c)); },
                                     [&](QString e) {
                                         ++completions;
                                         failure = e;
                                     }});
        };
        invoke(payload);
        const QList<QByteArray> expected = {payload,
                                            payload.toUpper(),
                                            QByteArray("XYZ\0\n", 5),
                                            payload,
                                            payload,
                                            QByteArray("ab\0", 3),
                                            payload + QByteArray(1, char(39)),
                                            QByteArray("Q:") + payload,
                                            payload.toUpper(),
                                            payload};
        if (completions != 1 || !failure.isEmpty() || result.size() != 1 || result[0].bytes != expected[kind])
        {
            return 10 + kind;
        }
        if (kind == 6)
        {
            auto original = std::move(instance);
            instance      = type.create(
                {
                    {"check", true}
            },
                {},
                &error);
            if (!instance)
            {
                return 6;
            }
            invoke(expected[kind]);
            if (!failure.isEmpty() || result.size() != 1 || result[0].bytes != payload)
            {
                return 30;
            }
            invoke("bad");
            if (failure.isEmpty() || !result.isEmpty())
            {
                return 30;
            }
            bool stopped = false;
            instance->cancel([&] { stopped = true; });
            if (!stopped)
            {
                return 7;
            }
            instance = std::move(original);
        }
        if (kind == 7 && instance->configuration().value("prefix").toByteArray() != QByteArray("Q:"))
        {
            return 36;
        }
        if (kind == 8)
        {
            invoke(payload, 1);
            if (result[0].bytes != payload.toLower() || result[0].port != 1)
            {
                return 31;
            }
        }
        if (kind == 9)
        {
            invoke("!");
            if (failure.isEmpty() || instance->diagnostics().isEmpty())
            {
                return 32;
            }
        }
        if (kind == 3)
        {
            invoke("#drop");
            if (completions != 1 || !result.isEmpty())
            {
                return 33;
            }
        }
        if (kind == 4 || kind == 5)
        {
            invoke(payload.first(1));
            if (!result.isEmpty())
            {
                return 34;
            }
            invoke(payload.sliced(1));
            if (result.size() != 1 || result[0].bytes != expected[kind])
            {
                return 35;
            }
        }
        if (kind == 4)
        {
            invoke("first\nsecond\n");
            if (completions != 1 || result.size() != 2 || result[0].bytes != "first\n" || result[1].bytes != "second\n")
            {
                return 47;
            }
            if (invoke("ignored", 1) != Processor::AcceptResult::Rejected || completions || !result.isEmpty())
            {
                return 48;
            }
            invoke(QByteArray(65536, 'x'));
            if (!failure.isEmpty() || !result.isEmpty())
            {
                return 41;
            }
            invoke("\n");
            if (failure.isEmpty() || !result.isEmpty())
            {
                return 42;
            }
            invoke("new\n");
            if (result.size() != 1 || result.first().bytes != "new\n")
            {
                return 43;
            }
        }
        if (kind == 5)
        {
            invoke(QByteArray(1025, '\0'));
            if (failure.isEmpty() || !result.isEmpty())
            {
                return 44;
            }
            invoke(QByteArray(1, '\0'));
            if (result.size() != 1 || !result.first().bytes.isEmpty())
            {
                return 45;
            }
        }
        QList<qint64> samples;
        QElapsedTimer total;
        total.start();
        for (int n = 0; n < 10000; ++n)
        {
            QElapsedTimer timer;
            timer.start();
            invoke(payload);
            samples.append(timer.nsecsElapsed());
        }
        auto elapsed = total.nsecsElapsed();
        std::sort(samples.begin(), samples.end());
        PROCESS_MEMORY_COUNTERS memory {};
        GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
        rows.append(QJsonObject {
            {                  "case",                       names[kind]},
            {            "iterations",                             10000},
            {                "p50_us",            samples[5000] / 1000.0},
            {                "p95_us",            samples[9500] / 1000.0},
            {                "p99_us",            samples[9900] / 1000.0},
            {             "packets_s",                    1e13 / elapsed},
            {     "working_set_bytes",     double(memory.WorkingSetSize)},
            {"peak_working_set_bytes", double(memory.PeakWorkingSetSize)}
        });
        if (kind == 4 || kind == 5)
        {
            invoke(payload.first(1));
            if (!result.isEmpty())
            {
                return 46;
            }
        }
        if (kind == 4)
        {
            int  delivered    = 0;
            int  acknowledged = 0;
            bool blocked      = false;
            completions       = 0;
            instance->accept({"\nend\n"},
                             {[&](Processor::Chunk) {
                                  ++delivered;
                                  blocked = instance->accept({"nested"}, {{}, [&](QString) { ++completions; }})
                                         == Processor::AcceptResult::WouldBlock;
                                  instance->cancel([&] { ++acknowledged; });
                              },
                              [&](QString) { ++completions; }});
            if (!blocked || delivered != 1 || acknowledged != 1 || completions)
            {
                return 49;
            }
        }
        bool cancelled = false;
        instance->cancel([&] { cancelled = true; });
        if (!cancelled || invoke(payload) != Processor::AcceptResult::Rejected || completions || !result.isEmpty())
        {
            return 40;
        }
    }
    host.setProcessorCatalog(&host, plugin->info().id);
    if (!plugin->shutdown(&error) || !host.types.isEmpty())
    {
        return 8;
    }
    hosted->setHost(nullptr);
    host.setProcessorCatalog(nullptr);
    if (!loader.unload())
    {
        return 9;
    }
    auto json = QJsonDocument(rows).toJson();
    fwrite(json.constData(), 1, size_t(json.size()), stdout);
}
