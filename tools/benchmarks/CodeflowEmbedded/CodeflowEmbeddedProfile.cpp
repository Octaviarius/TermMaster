#include "Codeflow.h"
#include "EmbeddedRuntime.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QPointer>
#include <QSysInfo>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QtEndian>
#include <Termaster/Core/Processing/NativeProcessors.h>
#include <Termaster/Core/Processing/PacketStorage.h>
#include <Termaster/Core/Processing/ThreadedProcessor.h>
#include <Termaster/Core/SettingsSchema.h>
#include <Termaster/Lineflow.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace
{
void require(bool condition, const QString& error)
{
    if (!condition)
    {
        throw std::runtime_error(error.toStdString());
    }
}

double ms(const QElapsedTimer& clock)
{
    return double(clock.nsecsElapsed()) / 1000000.0;
}

double percentile(std::vector<double> samples, double quantile)
{
    std::sort(samples.begin(), samples.end());
    return samples.at(size_t(std::ceil(samples.size() * quantile)) - 1);
}

QString sourceCode(bool paired)
{
    QString code = "import asyncio, zlib\nfrom termaster import Processor, Property, Input, Output, handles\n"
                   "class Codeflow(Processor):\n"
                   "    enabled = Property(bool, default=True)\n"
                   "    copies = Property(int, default=1, minimum=1, maximum=2)\n";
    if (paired)
    {
        code += "    rx = Input(flow='rx')\n    rxout = Output(flow='rx')\n"
                "    tx = Input(flow='tx')\n    txout = Output(flow='tx')\n"
                "    @handles(rx, output=rxout)\n    def receive(self, data):\n"
                "        return [data] * self.copies if self.enabled else None\n"
                "    @handles(tx, output=txout)\n    def send(self, data):\n"
                "        return [data] * self.copies if self.enabled else None\n";
    }
    else
    {
        code += "    incoming = Input()\n    outgoing = Output()\n"
                "    @handles(incoming, output=outgoing)\n    def process(self, data):\n"
                "        return [data] * self.copies if self.enabled else None\n";
    }
    return code;
}

class Control final : public Processor
{
public:
    Control(QVariantMap configuration, Limits limits, int ports) :
        _configuration(std::move(configuration)), _limits(limits), _ports(ports)
    {
    }
    QVariantMap configuration() const override
    {
        return _configuration;
    }
    int inputCount() const override
    {
        return _ports;
    }
    int outputCount() const override
    {
        return _ports;
    }
    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        if (_stopped || input.port < 0 || input.port >= _ports || input.bytes.size() > _limits.maxBytes)
        {
            return AcceptResult::Rejected;
        }
        if (_busy[input.port])
        {
            return AcceptResult::WouldBlock;
        }
        const auto port = input.port;
        _busy[port]     = true;
        retainPacketBytes(input.bytes, "control");
        QPointer<Control> guard(this);
        if (callbacks.output)
        {
            callbacks.output(std::move(input));
        }
        if (!guard || _stopped)
        {
            return AcceptResult::Accepted;
        }
        _busy[port] = false;
        if (callbacks.completed)
        {
            callbacks.completed({});
        }
        return AcceptResult::Accepted;
    }
    void cancel(std::function<void()> done) override
    {
        _stopped = true;
        if (done)
        {
            done();
        }
    }

private:
    QVariantMap _configuration;
    Limits      _limits;
    int         _ports;
    bool        _busy[2] {};
    bool        _stopped = false;
};
template <bool Paired>
class AsyncPass final : public termaster::lineflow::Processor
{
public:
    static void describe(termaster::lineflow::NodeType<AsyncPass>& node)
    {
        namespace lf = termaster::lineflow;
        node.id(Paired ? "profile.async.paired" : "profile.async.single")
            .name("Async passthrough")
            .group("Control")
            .description("Pass packets through an asynchronous benchmark node.")
            .documentation(
                "## Usage\n\nBenchmark scheduling overhead with unchanged packets.\n\n## Example\n\nInput `41 00` produces `41 00`.\n\n## Limits\n\nSynthetic benchmark fixture; runtime packet and byte limits apply.");
        node.input("rx", &AsyncPass::process)
            .title(Paired ? "Wire" : "Data")
            .flow(lf::Flow::Rx)
            .returns(&AsyncPass::_rx);
        node.output("rxout", &AsyncPass::_rx).title(Paired ? "Bytes" : "Data").flow(lf::Flow::Rx);
        if constexpr (Paired)
        {
            node.input("tx", &AsyncPass::process).title("Bytes").flow(lf::Flow::Tx).returns(&AsyncPass::_tx);
            node.output("txout", &AsyncPass::_tx).title("Wire").flow(lf::Flow::Tx);
        }
    }

private:
    termaster::lineflow::Output           _rx;
    termaster::lineflow::Output           _tx;
    termaster::lineflow::Task<QByteArray> process(QByteArray data)
    {
        co_return data;
    }
};

struct PacketResult
{
    QPointer<QEventLoop>    loop;
    QElapsedTimer           clock;
    int                     completed = 0;
    QString                 error;
    QList<Processor::Chunk> output;
    std::vector<double>     latency;
    double                  finish[2] {};
    bool                    done[2] {};
    bool                    charged[2] {};
    qsizetype               queuedBytes     = 0;
    qsizetype               peakQueuedBytes = 0;
};

class Profile
{
public:
    EmbeddedRuntime                   runtime;
    ProcessorRegistry                 registry;
    QElapsedTimer                     total;
    QList<std::shared_ptr<Processor>> processors;
    QString                           error;
    double                            initializeMs = 0;
    double                            discoveryMs  = 0;

    bool dispatch = false;

    explicit Profile(const QString& path) : dispatch(!path.isEmpty())
    {
        total.start();
        QElapsedTimer clock;
        clock.start();
        require(runtime.initialize(QStringLiteral(EMBEDDED_PROFILE_HOME),
                                   QStringLiteral(EMBEDDED_PROFILE_SDK),
                                   QStringLiteral(EMBEDDED_PROFILE_HOST),
                                   &error),
                error);
        initializeMs = ms(clock);
        registerNativeProcessors(registry, "profile.native");
        termaster::lineflow::Registry async;
        async.add<AsyncPass<false>>();
        async.add<AsyncPass<true>>();
        for (auto type : async.types())
        {
            registry.registerType("profile.async", std::move(type));
        }
        for (const bool paired : {false, true})
        {
            auto type   = *registry.type(paired ? "native.duplex-bypass" : "native.bypass");
            type.id     = paired ? "profile.control.paired" : "profile.control.single";
            type.title  = "Low-level control";
            type.create = [paired](const QVariantMap& configuration, const Processor::Limits& limits, QString*) {
                return std::make_unique<Control>(configuration, limits, paired ? 2 : 1);
            };
            registry.registerType("profile.control", std::move(type));
        }
        Codeflow::registerProvider(registry, "profile.python");
        QString pass;
        if (dispatch)
        {
            QFile file(path);
            require(file.open(QIODevice::ReadOnly), file.errorString());
            pass = QString::fromUtf8(file.readAll());
            require(!pass.isEmpty(), "Empty pass example");
        }
        QVariantMap definitions;
        clock.restart();
        for (const bool paired : {false, true})
        {
            const QString suffix = paired ? "paired" : "single";
            QVariantMap   source {
                {  "code", dispatch && !paired ? pass : sourceCode(paired)},
                {"python",         QStringLiteral(EMBEDDED_PROFILE_PYTHON)}
            };
            const auto description = Codeflow::inspect(source, &error);
            require(!description.isEmpty(), error);
            source.insert("description", description);
            const QVariantMap parameters = dispatch && !paired ?
                                               QVariantMap {
            } :
                                               QVariantMap {{"enabled", true}, {"copies", 1}};
            auto              pipe       = Codeflow::definition("profile.pipe." + suffix, "Pipe", source, description);
            pipe.insert("defaults", parameters);
            definitions.insert(pipe.value("id").toString(), pipe);
            ProcessorCatalog::Type embedded;
            embedded.id             = "profile.embedded." + suffix;
            embedded.title          = "Embedded prototype";
            embedded.defaults       = parameters;
            embedded.settingsSchema = SettingsSchema::serializeValue(QVariantMap {
                {    "version",                           1},
                {       "type", "termaster.settings-schema"},
                {"description",        "Comparison fixture"},
                {    "content", description.value("schema")}
            });
            embedded.inputCount     = paired ? 2 : 1;
            embedded.outputCount    = embedded.inputCount;
            embedded.inputNames     = paired ? QStringList {"Rx", "Tx"} : QStringList {"Data"};
            embedded.outputNames    = embedded.inputNames;
            embedded.create = [source](const QVariantMap& parameters, const Processor::Limits& limits, QString* error) {
                return EmbeddedRuntime::create(source, parameters, limits, error);
            };
            registry.registerType("profile.embedded", std::move(embedded));
        }
        for (const auto& backend : QStringList {"control", "native", "async", "pipe", "embedded"})
        {
            for (const bool paired : {false, true})
            {
                const auto         leaf = leafId(backend, paired);
                const auto         id   = graphId(backend, paired);
                const QVariantList nodes {
                    QVariantMap { {"name", "first"}, {"type", leaf}, {"lane", paired ? "duplex" : "rx"}},
                    QVariantMap {{"name", "second"}, {"type", leaf}, {"lane", paired ? "duplex" : "rx"}}
                };
                definitions.insert(id,
                                   QVariantMap {
                                       {    "id",                                                           id},
                                       {  "name",                                                           id},
                                       {  "kind",                                                   "lineflow"},
                                       {"source", QVariantMap {{"channels", paired ? 2 : 1}, {"nodes", nodes}}}
                });
                if (dispatch && !paired)
                {
                    const auto single = id + ".one";
                    definitions.insert(single,
                                       QVariantMap {
                                           {    "id",  single                                                     },
                                           {  "name",                                                       single},
                                           {  "kind",                                                   "lineflow"},
                                           {"source",
                                            QVariantMap {{"channels", 1}, {"nodes", QVariantList {nodes.first()}}}}
                    });
                }
            }
        }
        const auto parsed = ProcessorRegistry::parseDefinitions(definitions, &error);
        require(bool(parsed), error);
        require(registry.publishDefinitions("profile.definitions", *parsed, &error), error);
        discoveryMs = ms(clock);
    }

    ~Profile()
    {
        for (const auto& processor : processors)
        {
            stop(processor);
        }
        processors.clear();
        registry.shutdown(1500);
        runtime.finalize();
    }

    static QString leafId(const QString& backend, bool paired)
    {
        if (backend == "native")
        {
            return paired ? "native.duplex-bypass" : "native.bypass";
        }
        return "profile." + backend + (paired ? ".paired" : ".single");
    }

    static QString graphId(const QString& backend, bool paired)
    {
        return "graph." + backend + (paired ? ".paired" : ".single");
    }

    void budget() const
    {
        require(total.elapsed() < 60000, "Comparison exceeded its 60-second work budget; lower --iterations");
    }

    std::shared_ptr<Processor> create(const QString& backend, const QString& facade, int nodes, bool paired)
    {
        budget();
        const auto prepared = registry.prepare(dispatch && !paired && nodes == 1 ? graphId(backend, false) + ".one" :
                                               nodes == 1                        ? leafId(backend, paired) :
                                                                                   graphId(backend, paired),
                                               {},
                                               {},
                                               &error);
        require(bool(prepared), error);
        auto processor = facade == "direct" ? prepared->instantiate({}, &error) :
                                              ThreadedProcessor::create(prepared, {}, &error);
        require(bool(processor), error);
        processors.append(processor);
        return processor;
    }

    std::shared_ptr<PacketResult> packet(Processor& processor, const QByteArray& input, bool paired)
    {
        budget();
        QEventLoop loop;
        QTimer     deadline;
        QTimer     retry;
        deadline.setSingleShot(true);
        retry.setInterval(1);
        QObject::connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);
        const auto result = std::make_shared<PacketResult>();
        result->loop      = &loop;
        result->clock.start();
        const int  count = paired ? 2 : 1;
        bool       accepted[2] {};
        const auto admit = [&] {
            for (int port = 0; port < count; ++port)
            {
                if (accepted[port])
                {
                    continue;
                }
                const auto status = processor.accept({input, port},
                                                     {[result](Processor::Chunk output) {
                                                          result->output.append(std::move(output));
                                                      },
                                                      [result, port, count, bytes = input.size()](QString error) {
                                                          if (!error.isEmpty())
                                                          {
                                                              result->error = std::move(error);
                                                          }
                                                          result->done[port] = true;
                                                          if (result->charged[port])
                                                          {
                                                              result->queuedBytes   -= bytes;
                                                              result->charged[port]  = false;
                                                          }
                                                          result->finish[port] = ms(result->clock);
                                                          result->latency.push_back(result->finish[port]);
                                                          if (++result->completed == count && result->loop)
                                                          {
                                                              result->loop->quit();
                                                          }
                                                      }});
                if (status == Processor::AcceptResult::Rejected)
                {
                    result->error = "Processor rejected comparison packet";
                    loop.quit();
                    return;
                }
                accepted[port] = status == Processor::AcceptResult::Accepted;
                if (accepted[port] && !result->done[port])
                {
                    result->charged[port]    = true;
                    result->queuedBytes     += input.size();
                    result->peakQueuedBytes  = std::max(result->peakQueuedBytes, result->queuedBytes);
                }
            }
            if (accepted[0] && (!paired || accepted[1]))
            {
                retry.stop();
            }
        };
        QObject::connect(&retry, &QTimer::timeout, &loop, admit);
        retry.start();
        admit();
        if (result->completed != count && result->error.isEmpty())
        {
            deadline.start(5000);
            loop.exec();
        }
        require(result->error.isEmpty(), result->error);
        require(result->completed == count, "Processor comparison timed out");
        require(result->output.size() == count, "Output packet count differs from input packet count");
        int seen[2] {};
        for (const auto& output : result->output)
        {
            require(output.port >= 0 && output.port < count, "Output port is invalid");
            require(output.bytes == input, "Comparison output bytes differ from input");
            ++seen[output.port];
        }
        for (int port = 0; port < count; ++port)
        {
            require(seen[port] == 1, "Output lane packet count mismatch");
        }
        return result;
    }

    double stop(const std::shared_ptr<Processor>& processor)
    {
        QElapsedTimer clock;
        clock.start();
        QEventLoop           loop;
        QPointer<QEventLoop> guard(&loop);
        auto                 stopped = std::make_shared<bool>(false);
        QTimer               timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        processor->cancel([stopped, guard] {
            *stopped = true;
            if (guard)
            {
                guard->quit();
            }
        });
        if (!*stopped)
        {
            timer.start(3000);
            loop.exec();
        }
        return *stopped ? ms(clock) : -1.0;
    }

    QVariantMap sample(Processor& processor, int bytes, int iterations, bool paired)
    {
        QByteArray input(bytes, char(0xa5));
        if (bytes > 0)
        {
            input[0] = 0;
        }
        if (bytes > 1)
        {
            input[1] = char(0xff);
        }
        for (int i = 0; i < 16; ++i)
        {
            packet(processor, input, paired);
        }
        std::vector<double> latencies;
        std::vector<double> rx;
        std::vector<double> tx;
        double              maxSkew         = 0;
        qsizetype           peakQueuedBytes = 0;
        QElapsedTimer       clock;
        clock.start();
        for (int i = 0; i < iterations; ++i)
        {
            if (dispatch && !paired)
            {
                qToBigEndian(quint32(i), input.data() + 2);
            }
            const auto result = packet(processor, input, paired);
            peakQueuedBytes   = std::max(peakQueuedBytes, result->peakQueuedBytes);
            latencies.insert(latencies.end(), result->latency.begin(), result->latency.end());
            if (paired)
            {
                rx.push_back(result->finish[0]);
                tx.push_back(result->finish[1]);
                maxSkew = std::max(maxSkew, std::abs(result->finish[0] - result->finish[1]));
            }
        }
        const double elapsed = ms(clock);
        const int    packets = iterations * (paired ? 2 : 1);
        QVariantMap  result {
            {"peakQueuedBytes", peakQueuedBytes},
            {"packetBytes", bytes},
            {"iterations", iterations},
            {"packets", packets},
            {"warmupIterationsExcluded", 16},
            {"elapsedMs", elapsed},
            {"packetsps", packets / (elapsed / 1000.0)},
            {"throughputMiBps", double(bytes) * packets / (1024.0 * 1024.0) / (elapsed / 1000.0)},
            {"p50packetms", percentile(latencies, .50)},
            {"p95packetms", percentile(latencies, .95)}
        };
        if (paired)
        {
            result.insert("rxPackets", iterations);
            result.insert("txPackets", iterations);
            result.insert("rxP95ms", percentile(rx, .95));
            result.insert("txP95ms", percentile(tx, .95));
            result.insert("maxCompletionSkewMs", maxSkew);
        }
        return result;
    }

    void finish()
    {
        processors.clear();
        require(registry.shutdown(3000, &error), error);
        require(runtime.instanceCount() == 0, "Embedded processors remained alive after cancellation and join");
        require(runtime.finalize(&error), error);
    }
};
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    QVariantMap      report {
        {   "configuration",             QStringLiteral(EMBEDDED_PROFILE_CONFIGURATION)                            },
        {"pythonExecutable",                                                QStringLiteral(EMBEDDED_PROFILE_PYTHON)},
        {      "pythonHome",                                                  QStringLiteral(EMBEDDED_PROFILE_HOME)},
        {         "sdkRoot",                                                   QStringLiteral(EMBEDDED_PROFILE_SDK)},
        {    "architecture",                                                     QSysInfo::currentCpuArchitecture()},
        {   "cpuIdentifier",                                           qEnvironmentVariable("PROCESSOR_IDENTIFIER")},
        {     "logicalCpus",                                                            QThread::idealThreadCount()},
        { "operatingSystem",                                                          QSysInfo::prettyProductName()},
        {       "qtVersion",                                                        QString::fromLatin1(qVersion())},
        {    "bufferPolicy",
         "Owned PyBytes input and copied QByteArray output; pipe additionally frames and copies IPC bytes"         },
        {           "scope",            "Processor API and Lineflow only; renderer and terminal transport excluded"},
        {   "startupPolicy",
         "First verified empty packet; fresh pipe host per runtime, embedded interpreter/imports reused within run"}
    };
    int status = 0;
    try
    {
        QString     dispatchPath;
        int         iterations = 1000;
        QStringList order {"native", "pipe", "embedded"};
        const auto  arguments = application.arguments();
        for (int i = 1; i < arguments.size(); ++i)
        {
            if (arguments[i] == "--iterations" && i + 1 < arguments.size())
            {
                iterations = arguments[++i].toInt();
            }
            else if (arguments[i] == "--dispatch" && i + 1 < arguments.size())
            {
                dispatchPath = arguments[++i];
            }
            else if (arguments[i] == "--order" && i + 1 < arguments.size())
            {
                order = arguments[++i].split(',');
            }
            else
            {
                throw std::runtime_error(
                    "Usage: CodeflowEmbeddedProfile [--iterations 1000] [--order control,native,async,pipe,embedded]");
            }
        }
        require(iterations >= 10 && iterations <= 10000, "Iterations must be between 10 and 10000");
        auto sorted = order;
        sorted.sort();
        require(sorted == QStringList {"embedded", "native", "pipe"}
                    || sorted == QStringList {"async", "control", "embedded", "native", "pipe"},
                "Order must contain each of the original three or all five backends exactly once");
        report.insert("backendOrder", order);
        Profile profile(dispatchPath);
        report.insert("dispatch", profile.dispatch);
        report.insert("pythonVersion", profile.runtime.version());
        report.insert("embeddedInitializeMs", profile.initializeMs);
        report.insert("metadataDiscoveryMsExcluded", profile.discoveryMs);
        QVariantList cases;
        for (const auto& backend : order)
        {
            for (const auto& facade : QStringList {"direct", "threaded"})
            {
                for (const int nodes : {1, 2})
                {
                    QElapsedTimer startup;
                    startup.start();
                    auto processor = profile.create(backend, facade, nodes, false);
                    profile.packet(*processor, {}, false);
                    const double startupMs = ms(startup);
                    QVariantList samples;
                    for (const int size : {16, 64, 1024, 65536})
                    {
                        samples.append(profile.sample(*processor,
                                                      size,
                                                      size == 65536 ? std::max(10, iterations / 10) : iterations,
                                                      false));
                    }
                    const double stopMs = profile.stop(processor);
                    require(stopMs >= 0, "Cancellation did not acknowledge quiescence");
                    processor.reset();
                    cases.append(QVariantMap {
                        {  "backend",   backend},
                        {   "facade",    facade},
                        {    "nodes",     nodes},
                        {"startupMs", startupMs},
                        {   "stopMs",    stopMs},
                        {  "samples",   samples}
                    });
                    profile.processors.clear();
                }
                QElapsedTimer pairedStartup;
                pairedStartup.start();
                auto paired = profile.create(backend, facade, 1, true);
                profile.packet(*paired, {}, true);
                const double pairedStartupMs = ms(pairedStartup);
                const auto   sample          = profile.sample(*paired, 1024, std::max(10, iterations / 4), true);
                const double pairedStopMs    = profile.stop(paired);
                require(pairedStopMs >= 0, "Paired cancellation did not acknowledge");
                cases.append(QVariantMap {
                    {  "backend",               backend},
                    {   "facade",                facade},
                    {    "nodes",                     1},
                    {   "paired",                  true},
                    {"startupMs",       pairedStartupMs},
                    {   "stopMs",          pairedStopMs},
                    {  "samples", QVariantList {sample}}
                });
                paired.reset();
                profile.processors.clear();
            }
        }
        report.insert("cases", cases);
        report.insert("totalMs", ms(profile.total));
        profile.finish();
        report.insert("finalizedAfterJoinedWorkers", true);
    }
    catch (const std::exception& error)
    {
        report.insert("error", QString::fromUtf8(error.what()));
        status = 1;
    }
    QTextStream(stdout) << QJsonDocument::fromVariant(report).toJson(QJsonDocument::Indented);
    return status;
}
