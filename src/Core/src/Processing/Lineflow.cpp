#include <QJsonDocument>
#include <QLoggingCategory>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <Termaster/Core/Processing/Lineflow.h>
#include <Termaster/Core/Processing/LineflowEndpoint.h>
#include <Termaster/Core/Processing/PacketStorage.h>
#include <Termaster/Core/Processing/ProcessorBlocks.h>
#include <Termaster/Core/Processing/ProcessorRegistry.h>
#include <algorithm>
#include <exception>

namespace
{
Q_LOGGING_CATEGORY(lineflowLog, "termaster.processing.lineflow")
Q_LOGGING_CATEGORY(lineflowLogTrace, "termaster.processing.lineflow.trace", QtInfoMsg)

QVariant ownedValue(const QVariant& value)
{
    if (value.metaType().id() == QMetaType::QString)
    {
        const auto text = value.toString();
        return QString(text.constData(), text.size());
    }
    if (value.metaType().id() == QMetaType::QVariantMap)
    {
        QVariantMap result;
        const auto  map = value.toMap();
        for (auto it = map.begin(); it != map.end(); ++it)
        {
            result.insert(QString(it.key().constData(), it.key().size()), ownedValue(it.value()));
        }
        return result;
    }
    if (value.metaType().id() == QMetaType::QVariantList || value.metaType().id() == QMetaType::QStringList)
    {
        QVariantList result;
        for (const auto& item : value.toList())
        {
            result.push_back(ownedValue(item));
        }
        return result;
    }
    return value;
}
QStringList lineflowNames(const QVariantMap& block, int channels, bool input)
{
    const auto value = block.value(input ? "inputNames" : "outputNames").toStringList();
    if (!value.isEmpty())
    {
        QStringList owned;
        for (const auto& name : value)
        {
            owned.append(QString(name.constData(), name.size()));
        }
        return owned;
    }
    if (channels == 1)
    {
        return {input ? QStringLiteral("Input") : QStringLiteral("Output")};
    }
    return input ? QStringList {"Device Rx", "Terminal Tx"} : QStringList {"Terminal Rx", "Device Tx"};
}
} // namespace

std::unique_ptr<Lineflow> Lineflow::compose(std::vector<std::shared_ptr<Processor>> nodes,
                                            QVariantMap                             configuration,
                                            Limits                                  limits,
                                            QStringList                             nodeNames,
                                            int                                     channels,
                                            std::vector<int>                        lanes,
                                            std::vector<bool>                       flipped,
                                            QStringList                             inputNames,
                                            QStringList                             outputNames)
{
    Prepared prepared;
    prepared._configuration = std::move(configuration);
    prepared._limits        = limits;
    prepared._channels      = channels;
    prepared._inputNames    = inputNames.isEmpty() ? lineflowNames({}, channels, true) : std::move(inputNames);
    prepared._outputNames   = outputNames.isEmpty() ? lineflowNames({}, channels, false) : std::move(outputNames);
    auto result             = std::unique_ptr<Lineflow>(new Lineflow(prepared));
    result->_nodes          = std::move(nodes);
    result->_nodeNames      = std::move(nodeNames);
    result->_lanes          = lanes.empty() ? std::vector<int>(result->_nodes.size(), 0) : std::move(lanes);
    result->_flipped        = flipped.empty() ? std::vector<bool>(result->_nodes.size(), false) : std::move(flipped);
    result->_connectOutputs();
    return result;
}

QVariantMap Lineflow::Prepared::configuration() const
{
    return _configuration;
}

QStringList Lineflow::Prepared::inputNames() const
{
    return _inputNames;
}
QStringList Lineflow::Prepared::outputNames() const
{
    return _outputNames;
}

int Lineflow::Prepared::inputCount() const
{
    return _channels;
}
int Lineflow::Prepared::outputCount() const
{
    return _channels;
}

std::unique_ptr<Lineflow> Lineflow::Prepared::instantiate(ProcessorRegistry& registry, QString* error) const
{
    return instantiate(registry, QVariantMap {}, error);
}

std::unique_ptr<Lineflow> Lineflow::Prepared::instantiate(ProcessorRegistry& registry,
                                                          const QVariantMap& overrides,
                                                          QString*           error) const
{
    QSet<QString> paths;
    for (const auto& node : _nodes)
    {
        paths.insert(node.path);
    }
    for (auto it = overrides.begin(); it != overrides.end(); ++it)
    {
        if (!paths.contains(it.key()) || it.value().metaType().id() != QMetaType::QVariantMap)
        {
            if (error)
            {
                *error = QStringLiteral("Unknown processor occurrence or invalid override map: ") + it.key();
            }
            return {};
        }
    }

    QVariantMap              effectiveNodes;
    std::vector<QVariantMap> configurations;
    for (const auto& node : _nodes)
    {
        auto configuration = node.endpointChannels ?
                                 LineflowEndpoint::resolveConfiguration(node.configuration,
                                                                        overrides.value(node.path).toMap(),
                                                                        node.endpointChannels,
                                                                        error) :
                                 registry.resolveConfiguration(node.type,
                                                               node.configuration,
                                                               overrides.value(node.path).toMap(),
                                                               error);
        if (!configuration)
        {
            return {};
        }
        configurations.push_back(ownedValue(*configuration).toMap());
        effectiveNodes.insert(node.path, configurations.back());
    }

    auto runtime = std::unique_ptr<Lineflow>(new Lineflow(*this));
    runtime->_configuration.insert(QStringLiteral("overrides"), ownedValue(overrides));
    runtime->_configuration.insert(QStringLiteral("effectiveNodes"), effectiveNodes);
    for (size_t index = 0; index < _nodes.size(); ++index)
    {
        std::shared_ptr<Processor> processor;
        if (_nodes[index].endpointChannels)
        {
            processor = LineflowEndpoint::create(configurations[index], _nodes[index].endpointChannels, _limits, error);
        }
        else
        {
            processor = registry.create(_nodes[index].type, configurations[index], _limits, error);
        }
        if (!processor)
        {
            return {};
        }
        const int ports = _nodes[index].lane == 2 ? 2 : 1;
        if (processor->inputCount() != ports || processor->outputCount() != ports)
        {
            if (error)
            {
                *error = QStringLiteral("Lineflow processor port shape changed after preparation");
            }
            return {};
        }
        runtime->_nodes.push_back(std::move(processor));
        runtime->_lanes.push_back(_nodes[index].lane);
        runtime->_flipped.push_back(_nodes[index].flipped);
    }
    runtime->_connectOutputs();
    return runtime;
}

std::shared_ptr<const Lineflow::Prepared> Lineflow::prepare(const QVariantMap& blocks,
                                                            const QString&     id,
                                                            ProcessorRegistry& registry,
                                                            Limits             limits,
                                                            QString*           error)
{
    qCDebug(lineflowLogTrace) << "Preparation requested";
    auto fail = [error](QString message) {
        if (error)
        {
            *error = std::move(message);
        }
    };
    if (limits.maxBytes <= 0 || limits.maxChunks <= 0 || limits.maxDepth <= 0 || limits.maxInstances <= 0
        || limits.eventBudget <= 0 || limits.maxSteps <= 0)
    {
        fail(QStringLiteral("Invalid processing limits"));
        return {};
    }
    auto result                                       = std::make_shared<Prepared>();
    result->_limits                                   = limits;
    // Restrict persisted input to JSON value types; reject QObject and custom mutable payloads.
    qsizetype                                 values  = 0;
    std::function<bool(const QVariant&, int)> bounded = [&](const QVariant& value, int depth) {
        if (++values > limits.maxBytes || qint64(depth) > qint64(limits.maxDepth) + 8)
        {
            return false;
        }
        auto type = value.metaType().id();
        if (type == QMetaType::QVariantMap)
        {
            const auto map = value.toMap();
            for (auto it = map.begin(); it != map.end(); ++it)
            {
                if (!bounded(it.value(), depth + 1))
                {
                    return false;
                }
            }
            return true;
        }
        if (type == QMetaType::QVariantList || type == QMetaType::QStringList)
        {
            for (const auto& item : value.toList())
            {
                if (!bounded(item, depth + 1))
                {
                    return false;
                }
            }
            return true;
        }
        return !value.isValid() || type == QMetaType::QString || type == QMetaType::Bool || type == QMetaType::Int
            || type == QMetaType::UInt || type == QMetaType::LongLong || type == QMetaType::ULongLong
            || type == QMetaType::Double;
    };
    if (!bounded(blocks, 0)
        || QJsonDocument::fromVariant(blocks).toJson(QJsonDocument::Compact).size() > limits.maxBytes)
    {
        fail(QStringLiteral("Lineflow configuration exceeds bounds or contains unsupported values"));
        return {};
    }
    if (!ProcessorBlocks::validate(blocks, error))
    {
        return {};
    }

    result->_channels    = blocks.value(id).toMap().value("channels", 1).toInt();
    result->_inputNames  = lineflowNames(blocks.value(id).toMap(), result->_channels, true);
    result->_outputNames = lineflowNames(blocks.value(id).toMap(), result->_channels, false);
    QSet<QString>                                                       visiting;
    QString                                                             problem;
    qsizetype                                                           visitedNodes = 0;
    std::function<bool(const QString&, int, const QString&, int, bool)> expand =
        [&](const QString& key, int depth, const QString& prefix, int placement, bool flipped) {
            if (depth > limits.maxDepth)
            {
                problem = QStringLiteral("Lineflow reference depth exceeded");
                return false;
            }
            if (visiting.contains(key))
            {
                problem = QStringLiteral("Lineflow reference cycle: ") + key;
                return false;
            }
            if (!blocks.contains(key) || blocks.value(key).metaType().id() != QMetaType::QVariantMap)
            {
                problem = QStringLiteral("Missing lineflow block: ") + key;
                return false;
            }
            const auto block = blocks.value(key).toMap();
            if (block.value(QStringLiteral("id")).toString() != key
                || block.value(QStringLiteral("nodes")).metaType().id() != QMetaType::QVariantList)
            {
                problem = QStringLiteral("Invalid lineflow block: ") + key;
                return false;
            }
            const int  channels = block.value("channels", 1).toInt();
            const auto start    = result->_nodes.size();
            visiting.insert(key);
            const auto addEndpoint = [&](const QString& name) {
                if (++visitedNodes > limits.maxInstances || result->_nodes.size() >= size_t(limits.maxInstances))
                {
                    problem = QStringLiteral("Lineflow expanded node limit exceeded by endpoints");
                    return false;
                }
                const auto configuration = block.value(name).toMap();
                if (configuration.value("enabled").toBool()
                    && configuration.value("recordingMode").toString() == "lines")
                {
                    problem = QStringLiteral("Rendered line recording requires the terminal root final endpoint");
                    return false;
                }
                const auto path = prefix.isEmpty() ? '@' + name : prefix + "/@" + name;
                result->_nodes.push_back(
                    {path, {}, ownedValue(block.value(name).toMap()).toMap(), channels == 2 ? 2 : 0, false, channels});
                return true;
            };
            if (!addEndpoint(QStringLiteral("initial")))
            {
                return false;
            }
            for (const auto& value : block.value(QStringLiteral("nodes")).toList())
            {
                if (value.metaType().id() != QMetaType::QVariantMap)
                {
                    problem = QStringLiteral("Invalid lineflow node");
                    return false;
                }
                if (++visitedNodes > limits.maxInstances)
                {
                    problem = QStringLiteral("Lineflow expanded node limit exceeded");
                    return false;
                }
                const auto node     = value.toMap();
                const auto nodeName = node.value(QStringLiteral("name")).toString();
                const auto path     = prefix.isEmpty() ? nodeName : prefix + QLatin1Char('/') + nodeName;
                const auto laneName = node.value("lane", "rx").toString();
                const int  lane     = laneName == "duplex" ? 2 : laneName == "tx" ? 1 : 0;
                if (node.contains(QStringLiteral("reference")))
                {
                    if (node.contains(QStringLiteral("type")) || node.contains(QStringLiteral("configuration"))
                        || node.value(QStringLiteral("reference")).metaType().id() != QMetaType::QString)
                    {
                        problem = QStringLiteral(
                            "Reference nodes require a block reference without processor configuration");
                        return false;
                    }
                    const auto target        = node.value("reference").toString();
                    const int  childChannels = blocks.value(target).toMap().value("channels", 1).toInt();
                    if ((childChannels == 2) != (lane == 2) || (channels == 1 && childChannels != 1))
                    {
                        problem = QStringLiteral("Lineflow reference shape does not match its lane");
                        return false;
                    }
                    if (!expand(target, depth + 1, path, lane, node.value("flipped", false).toBool()))
                    {
                        return false;
                    }
                }
                else
                {
                    const auto type = node.value(QStringLiteral("type")).toString();
                    if (node.contains(QStringLiteral("configuration"))
                        && node.value(QStringLiteral("configuration")).metaType().id() != QMetaType::QVariantMap)
                    {
                        problem = QStringLiteral("Invalid processor configuration");
                        return false;
                    }
                    const auto metadata = registry.type(type);
                    if (!metadata || (metadata->inputCount != metadata->outputCount)
                        || (metadata->inputCount != 1 && metadata->inputCount != 2)
                        || ((metadata->inputCount == 2) != (lane == 2)) || (channels == 1 && metadata->inputCount != 1))
                    {
                        problem = QStringLiteral("Lineflow node port shape does not match its lane");
                        return false;
                    }
                    const auto configuration = node.value(QStringLiteral("configuration")).toMap();
                    if (!registry.validateConfiguration(type, configuration, &problem))
                    {
                        return false;
                    }
                    if (result->_nodes.size() >= size_t(limits.maxInstances))
                    {
                        problem = QStringLiteral("Lineflow instance limit exceeded");
                        return false;
                    }
                    result->_nodes.push_back({QString(path.constData(), path.size()),
                                              QString(type.constData(), type.size()),
                                              ownedValue(configuration).toMap(),
                                              lane,
                                              node.value("flipped", false).toBool()});
                }
            }
            if (!addEndpoint(QStringLiteral("final")))
            {
                return false;
            }
            if (channels == 1 && placement >= 0)
            {
                if (placement == 1)
                {
                    std::reverse(result->_nodes.begin() + qsizetype(start), result->_nodes.end());
                }
                for (size_t index = start; index < result->_nodes.size(); ++index)
                {
                    result->_nodes[index].lane = placement;
                }
            }
            if (channels == 2 && flipped)
            {
                std::reverse(result->_nodes.begin() + qsizetype(start), result->_nodes.end());
                for (size_t index = start; index < result->_nodes.size(); ++index)
                {
                    auto& node = result->_nodes[index];
                    if (node.lane == 2)
                    {
                        node.flipped = !node.flipped;
                    }
                    else
                    {
                        node.lane = 1 - node.lane;
                    }
                }
            }
            visiting.remove(key);
            return true;
        };
    if (!expand(id, 1, QString {}, -1, false))
    {
        fail(problem);
        return {};
    }
    result->_configuration = {
        {    QStringLiteral("id"),     id},
        {QStringLiteral("blocks"), blocks}
    };
    result->_configuration = ownedValue(result->_configuration).toMap();
    return result;
}

Lineflow::Lineflow(const Prepared& prepared) :
    _configuration(prepared._configuration), _limits(prepared._limits), _roots(size_t(prepared._channels)),
    _channels(prepared._channels), _inputNames(prepared._inputNames), _outputNames(prepared._outputNames)
{
    for (const auto& node : prepared._nodes)
    {
        _nodeNames.append(node.path);
    }
}

Lineflow::~Lineflow() = default;
QVariantMap Lineflow::configuration() const
{
    return _configuration;
}
int Lineflow::inputCount() const
{
    return _channels;
}
int Lineflow::outputCount() const
{
    return _channels;
}

QString Lineflow::inputName(int port) const
{
    return port >= 0 && port < _channels ? _inputNames[port] : QString {};
}
QString Lineflow::outputName(int port) const
{
    return port >= 0 && port < _channels ? _outputNames[port] : QString {};
}

void Lineflow::activate(std::function<void(QString)> ready)
{
    if (_stopped || (_activationStarted && !_activated))
    {
        if (ready)
        {
            ready(QString::fromLatin1("Lineflow activation is unavailable"));
        }
        return;
    }
    if (_activated || _nodes.empty())
    {
        _activated = true;
        if (ready)
        {
            ready({});
        }
        return;
    }
    _activationStarted            = true;
    _activationReady              = std::move(ready);
    _activating                   = _nodes.size();
    const auto         generation = _generation;
    QPointer<Lineflow> guard(this);
    for (size_t index = 0; index < _nodes.size(); ++index)
    {
        auto once       = std::make_shared<bool>(false);
        auto completion = [guard, generation, index, once](QString error) {
            if (*once || !guard || guard->_stopped || guard->_generation != generation)
            {
                return;
            }
            *once = true;
            if (!error.isEmpty())
            {
                guard->_fail(guard->_nodeError(index, error));
                return;
            }
            if (--guard->_activating == 0)
            {
                guard->_activated = true;
                auto ready        = std::move(guard->_activationReady);
                if (ready)
                {
                    ready({});
                }
            }
        };
        try
        {
            _nodes[index]->activate(completion);
        }
        catch (const std::exception& exception)
        {
            completion(QString::fromUtf8(exception.what()));
        }
        catch (...)
        {
            completion(QString::fromLatin1("Processor activation threw"));
        }
        if (!guard || guard->_stopped || guard->_generation != generation)
        {
            return;
        }
    }
}

Processor::AcceptResult Lineflow::accept(Chunk input, Callbacks callbacks)
{
    qCDebug(lineflowLogTrace) << "Invocation submitted port/bytes" << input.port << input.bytes.size();
    if (_activationStarted && !_activated && !_stopped)
    {
        return AcceptResult::WouldBlock;
    }
    if (_stopped || input.port < 0 || input.port >= _channels || input.bytes.size() > _limits.maxBytes)
    {
        return AcceptResult::Rejected;
    }
    auto& root = _roots[size_t(input.port)];
    if (root.active || _queue.size() >= size_t(_limits.maxChunks)
        || input.bytes.size() > _limits.maxBytes - _queuedBytes)
    {
        qCDebug(lineflowLogTrace) << "Invocation backpressure";
        return AcceptResult::WouldBlock;
    }
    const auto origin = input.port;
    root.active       = true;
    root.callbacks    = std::move(callbacks);
    root.outputBytes  = 0;
    root.outputChunks = 0;
    retainPacketBytes(input.bytes, "lineflow.graph");
    const auto first  = _nextStage(origin == 0 ? -1 : int(_nodes.size()), origin);
    input.port        = first == _nodes.size() ? origin : _lanes[first] == 2 ? origin ^ int(_flipped[first]) : 0;
    _queuedBytes     += input.bytes.size();
    _queue.push_back({first, std::move(input), origin, std::make_shared<Budget>(Budget {_limits.maxSteps})});
    _schedule();
    return AcceptResult::Accepted;
}

size_t Lineflow::_nextStage(int from, int direction) const
{
    const int step = direction == 0 ? 1 : -1;
    for (int index = from + step; index >= 0 && index < int(_nodes.size()); index += step)
    {
        if (_lanes[size_t(index)] == direction || _lanes[size_t(index)] == 2)
        {
            return size_t(index);
        }
    }
    return _nodes.size();
}

void Lineflow::_connectOutputs()
{
    // Immutable preparations keep both endpoint addresses available for overrides.
    // Elide disabled recorders so ordinary processing keeps its queue/step budgets.
    for (size_t index = 0; index < _nodes.size();)
    {
        const auto name = _nodeNames.value(qsizetype(index)).section('/', -1);
        if ((name == "@initial" || name == "@final") && !_nodes[index]->configuration().value("enabled").toBool())
        {
            _nodes.erase(_nodes.begin() + qsizetype(index));
            _nodeNames.removeAt(qsizetype(index));
            _lanes.erase(_lanes.begin() + qsizetype(index));
            _flipped.erase(_flipped.begin() + qsizetype(index));
        }
        else
        {
            ++index;
        }
    }
    _stages.resize(_nodes.size());
    _blocked.resize(_nodes.size());
    _admissionWakes.resize(_nodes.size());
    QPointer<Lineflow> guard(this);
    for (size_t index = 0; index < _nodes.size(); ++index)
    {
        _nodes[index]->setOutputHandler([guard, index](Chunk chunk) {
            if (guard && !guard->_stopped)
            {
                guard->_enqueueOutput(index,
                                      std::move(chunk),
                                      -1,
                                      -1,
                                      std::make_shared<Budget>(Budget {guard->_limits.maxSteps}));
            }
        });
        _nodes[index]->setAdmissionHandler([guard, index](const Chunk& chunk, std::function<void()> wake) {
            if (!guard || guard->_stopped)
            {
                return Admission::Closed;
            }
            return guard->_admitStage(index,
                                      chunk,
                                      -1,
                                      -1,
                                      std::make_shared<Budget>(Budget {guard->_limits.maxSteps}),
                                      std::move(wake));
        });
        _nodes[index]->setErrorHandler([guard, index](QString error) {
            if (guard && !guard->_stopped)
            {
                guard->_fail(guard->_nodeError(index, error.left(4096)));
            }
        });
    }
}

Processor::Admission Lineflow::_admitStage(size_t                  index,
                                           const Chunk&            chunk,
                                           int                     origin,
                                           int                     inputPort,
                                           std::shared_ptr<Budget> budget,
                                           std::function<void()>   wake)
{
    if (_stopped)
    {
        return Admission::Closed;
    }
    if (chunk.port < 0 || chunk.port >= _nodes[index]->outputCount() || chunk.bytes.size() > _limits.maxBytes)
    {
        _fail(_nodeError(index, QStringLiteral("Invalid output port or payload size")));
        return Admission::Closed;
    }
    const auto  emissionLimit = std::max(_limits.maxBytes, _limits.maxChunks);
    const auto* invocation    = inputPort < 0 ? nullptr : &_stages[index].inputs[size_t(inputPort)];
    const int   direction     = _lanes[index] == 2 ? chunk.port ^ int(_flipped[index]) : _lanes[index];
    const bool  final         = _nextStage(int(index), direction) == _nodes.size();
    if ((invocation
         && (invocation->chunks >= emissionLimit || chunk.bytes.size() > _limits.maxBytes - invocation->bytes))
        || (origin >= 0 && final
            && (_roots[size_t(origin)].outputChunks >= emissionLimit
                || chunk.bytes.size() > _limits.maxBytes - _roots[size_t(origin)].outputBytes)))
    {
        _fail(_nodeError(index, QStringLiteral("Lineflow output limit exceeded")));
        return Admission::Closed;
    }
    auto& slot = _admissionWakes[index][size_t((inputPort + 1) * 2 + chunk.port)];
    if (_queue.size() >= size_t(_limits.maxChunks) || chunk.bytes.size() > _limits.maxBytes - _queuedBytes)
    {
        slot = {std::move(wake), chunk.bytes.size()};
        return Admission::WouldBlock;
    }
    slot = {};
    _enqueueOutput(index, chunk, origin, inputPort, std::move(budget));
    return _stopped ? Admission::Closed : Admission::Accepted;
}

void Lineflow::_wakeAdmissions()
{
    if (_stopped || _queue.size() >= size_t(_limits.maxChunks))
    {
        return;
    }
    QPointer<Lineflow> guard(this);
    const auto         generation = _generation;
    for (auto& ports : _admissionWakes)
    {
        for (auto& slot : ports)
        {
            if (slot.callback && slot.bytes <= _limits.maxBytes - _queuedBytes)
            {
                auto wake = std::move(slot.callback);
                QTimer::singleShot(0, this, [guard, generation, wake = std::move(wake)] {
                    if (guard && !guard->_stopped && guard->_generation == generation)
                    {
                        wake();
                    }
                });
            }
        }
    }
}

void Lineflow::_enqueueOutput(size_t index, Chunk chunk, int origin, int inputPort, std::shared_ptr<Budget> budget)
{
    if (chunk.port < 0 || chunk.port >= _nodes[index]->outputCount())
    {
        _fail(_nodeError(index, QStringLiteral("Invalid output port")));
        return;
    }
    const int   direction     = _lanes[index] == 2 ? chunk.port ^ int(_flipped[index]) : _lanes[index];
    const auto  next          = _nextStage(int(index), direction);
    const auto  bytes         = chunk.bytes.size();
    const auto* invocation    = inputPort < 0 ? nullptr : &_stages[index].inputs[size_t(inputPort)];
    const auto  emissionLimit = std::max(_limits.maxBytes, _limits.maxChunks);
    const bool  final         = next == _nodes.size();
    if ((invocation && (invocation->chunks >= emissionLimit || bytes > _limits.maxBytes - invocation->bytes))
        || bytes > _limits.maxBytes - _queuedBytes || _queue.size() >= size_t(_limits.maxChunks)
        || (origin >= 0 && final
            && (_roots[size_t(origin)].outputChunks >= emissionLimit
                || bytes > _limits.maxBytes - _roots[size_t(origin)].outputBytes)))
    {
        _fail(_nodeError(index, QStringLiteral("Lineflow output or queue limit exceeded")));
        return;
    }
    if (invocation)
    {
        ++_stages[index].inputs[size_t(inputPort)].chunks;
        _stages[index].inputs[size_t(inputPort)].bytes += bytes;
    }
    if (origin >= 0 && final)
    {
        ++_roots[size_t(origin)].outputChunks;
        _roots[size_t(origin)].outputBytes += bytes;
    }
    chunk.port = final ? direction : _lanes[next] == 2 ? direction ^ int(_flipped[next]) : 0;
    retainPacketBytes(chunk.bytes, "lineflow.stage");
    _queuedBytes += bytes;
    _queue.push_back({next, std::move(chunk), origin, std::move(budget)});
    _schedule();
}

void Lineflow::_schedule()
{
    if (_scheduled || _pumping || _stopped)
    {
        return;
    }
    _scheduled = true;
    QTimer::singleShot(0, this, [this] {
        _scheduled = false;
        _pump();
    });
}

void Lineflow::_pump()
{
    if (_pumping || _stopped)
    {
        return;
    }
    _pumping = true;
    QPointer<Lineflow> guard(this);
    std::fill(_blocked.begin(), _blocked.end(), std::array<bool, 2> {});
    bool retry  = false;
    int  budget = _limits.eventBudget;
    while (!_stopped && budget-- > 0)
    {
        std::array<bool, 2> finalSeen {};
        auto                position = std::find_if(_queue.begin(), _queue.end(), [&](const Work& work) {
            if (work.stage == _nodes.size())
            {
                const auto port = size_t(work.chunk.port);
                if (finalSeen[port])
                {
                    return false;
                }
                finalSeen[port] = true;
                return !work.waiting || !*work.waiting;
            }
            return !_stages[work.stage].inputs[size_t(work.chunk.port)].pending
                && !_blocked[work.stage][size_t(work.chunk.port)];
        });
        if (position == _queue.end())
        {
            break;
        }
        if (position->stage == _nodes.size())
        {
            position->waiting = std::make_shared<bool>(false);
            auto token        = position->waiting;
            *token            = true;
            const auto work   = *position;
            if (work.budget->remaining <= 0)
            {
                _fail(QStringLiteral("Lineflow processing step limit exceeded"));
                if (!guard)
                {
                    return;
                }
                break;
            }
            const auto generation = _generation;
            auto       wake       = [guard, generation, token] {
                if (guard)
                {
                    QTimer::singleShot(0, guard, [guard, generation, token] {
                        if (guard && !guard->_stopped && guard->_generation == generation && *token)
                        {
                            *token = false;
                            guard->_schedule();
                        }
                    });
                }
            };
            Admission status;
            if (work.root < 0)
            {
                status = admitOutput(work.chunk, std::move(wake));
            }
            else
            {
                auto callbacks = _roots[size_t(work.root)].callbacks;
                if (callbacks.admit)
                {
                    status = callbacks.admit(work.chunk, std::move(wake));
                }
                else
                {
                    if (callbacks.output)
                    {
                        callbacks.output(work.chunk);
                    }
                    status = Admission::Accepted;
                }
            }
            if (!guard)
            {
                return;
            }
            if (_stopped || _generation != generation)
            {
                break;
            }
            if (status == Admission::Closed)
            {
                _fail(QStringLiteral("Lineflow output consumer closed"));
                if (!guard)
                {
                    return;
                }
                break;
            }
            if (status == Admission::Accepted)
            {
                --work.budget->remaining;
                const auto found = std::find_if(_queue.begin(), _queue.end(), [&](const Work& item) {
                    return item.waiting == token;
                });
                if (found != _queue.end())
                {
                    _queuedBytes -= found->chunk.bytes.size();
                    _queue.erase(found);
                }
                *token = false;
                _wakeAdmissions();
            }
            continue;
        }
        const auto positionIndex = std::distance(_queue.begin(), position);
        auto       work          = std::move(*position);
        _queue.erase(position);
        _queuedBytes -= work.chunk.bytes.size();
        _wakeAdmissions();
        const auto stageName = _nodeNames.value(qsizetype(work.stage));
        if (work.stage < _nodes.size()
            && (stageName == "@initial" || stageName == "@final" || stageName.endsWith("/@initial")
                || stageName.endsWith("/@final")))
        {
            // Private recorders synchronously forward one packet. Charging their
            // extra queue hop would let a Pacer outproduce its enclosing pump.
            // Lineage steps, bytes and resident chunks remain bounded below.
            ++budget;
        }
        if (work.budget->remaining <= 0)
        {
            _fail(QStringLiteral("Lineflow processing step limit exceeded"));
            if (!guard)
            {
                return;
            }
            break;
        }
        --work.budget->remaining;
        const int inputPort   = work.chunk.port;
        auto&     stage       = _stages[work.stage].inputs[size_t(inputPort)];
        stage.pending         = true;
        stage.root            = work.root;
        stage.budget          = work.budget;
        stage.bytes           = 0;
        stage.chunks          = 0;
        const auto generation = _generation;
        const auto invocation = ++stage.invocation;
        const auto retryInput = work.chunk;
        Callbacks  callbacks;
        callbacks.output = [guard,
                            generation,
                            invocation,
                            stageIndex = work.stage,
                            origin     = work.root,
                            inputPort,
                            budget = work.budget](Chunk chunk) {
            if (!guard || guard->_stopped || guard->_generation != generation)
            {
                return;
            }
            const auto& stage = guard->_stages[stageIndex].inputs[size_t(inputPort)];
            if (!stage.pending || stage.invocation != invocation)
            {
                return;
            }
            guard->_enqueueOutput(stageIndex, std::move(chunk), origin, inputPort, budget);
        };
        callbacks.admit = [guard,
                           generation,
                           invocation,
                           stageIndex = work.stage,
                           origin     = work.root,
                           inputPort,
                           budget = work.budget](const Chunk& chunk, std::function<void()> wake) {
            if (!guard || guard->_stopped || guard->_generation != generation)
            {
                return Admission::Closed;
            }
            const auto& stage = guard->_stages[stageIndex].inputs[size_t(inputPort)];
            if (!stage.pending || stage.invocation != invocation)
            {
                return Admission::Closed;
            }
            return guard->_admitStage(stageIndex,
                                      chunk,
                                      origin,
                                      inputPort,
                                      budget,
                                      [guard, generation, invocation, stageIndex, inputPort, wake = std::move(wake)] {
                                          if (!guard || guard->_stopped || guard->_generation != generation)
                                          {
                                              return;
                                          }
                                          const auto& stage = guard->_stages[stageIndex].inputs[size_t(inputPort)];
                                          if (stage.pending && stage.invocation == invocation && wake)
                                          {
                                              wake();
                                          }
                                      });
        };
        callbacks.completed = [guard, generation, invocation, stageIndex = work.stage, inputPort](QString error) {
            if (!guard || guard->_stopped || guard->_generation != generation)
            {
                return;
            }
            auto& stage = guard->_stages[stageIndex].inputs[size_t(inputPort)];
            if (!stage.pending || stage.invocation != invocation)
            {
                return;
            }
            stage.pending = false;
            if (!error.isEmpty())
            {
                guard->_fail(guard->_nodeError(stageIndex, QString(error.constData(), error.size())));
            }
            else
            {
                guard->_schedule();
            }
        };
        const auto status = _nodes[work.stage]->accept(std::move(work.chunk), std::move(callbacks));
        if (!guard)
        {
            return;
        }
        if (_stopped || _generation != generation)
        {
            break;
        }
        if (status == AcceptResult::WouldBlock)
        {
            stage.pending  = false;
            _queuedBytes  += retryInput.bytes.size();
            ++work.budget->remaining;
            _queue.insert(_queue.begin() + positionIndex, {work.stage, retryInput, work.root, work.budget});
            _blocked[work.stage][size_t(inputPort)] = true;
            retry                                   = true;
        }
        else if (status == AcceptResult::Rejected)
        {
            stage.pending = false;
            _fail(_nodeError(work.stage, QStringLiteral("Lineflow child rejected input")));
            if (!guard)
            {
                return;
            }
        }
    }
    _pumping = false;
    if (_stopped)
    {
        return;
    }
    for (int root = 0; root < _channels; ++root)
    {
        if (_roots[size_t(root)].active
            && std::none_of(_queue.begin(), _queue.end(), [root](const Work& work) { return work.root == root; })
            && std::none_of(_stages.begin(), _stages.end(), [root](const Stage& stage) {
                   return std::any_of(stage.inputs.begin(), stage.inputs.end(), [root](const Invocation& input) {
                       return input.pending && input.root == root;
                   });
               }))
        {
            _finish(root);
            if (!guard || guard->_stopped)
            {
                return;
            }
        }
    }
    if (retry && !_scheduled)
    {
        _scheduled = true;
        QTimer::singleShot(1, this, [this] {
            _scheduled = false;
            _pump();
        });
    }
    else if (budget < 0 && !_queue.empty())
    {
        _schedule();
    }
}

void Lineflow::_finish(int index)
{
    qCDebug(lineflowLogTrace) << "Invocation completed port" << index;
    auto& root     = _roots[size_t(index)];
    root.active    = false;
    auto completed = std::move(root.callbacks.completed);
    root.callbacks = {};
    if (completed)
    {
        completed({});
    }
}

QString Lineflow::_nodeError(size_t stage, const QString& error) const
{
    const auto    path   = stage < size_t(_nodeNames.size()) ? _nodeNames[qsizetype(stage)] : QString::number(stage);
    const QString prefix = QStringLiteral("Processing node [");
    if (error.startsWith(prefix) && error.indexOf(QStringLiteral("]: "), prefix.size()) > prefix.size())
    {
        return prefix + path + '/' + error.mid(prefix.size());
    }
    return prefix + path + QStringLiteral("]: ") + error;
}

void Lineflow::_fail(QString error)
{
    qCWarning(lineflowLog) << "Lineflow execution failed";
    _failure = std::move(error);
    _stopped = true;
    _cancelNodes();
}

void Lineflow::cancel(std::function<void()> quiescent)
{
    qCDebug(lineflowLogTrace) << "Cancellation requested";
    if (_quiescent)
    {
        if (quiescent)
        {
            quiescent();
        }
        return;
    }
    if (quiescent)
    {
        _cancelCallbacks.push_back(std::move(quiescent));
    }
    _activationReady = {};
    setOutputHandler({});
    setErrorHandler({});
    for (auto& root : _roots)
    {
        root.callbacks = {};
    }
    if (_stopped)
    {
        return;
    }
    _stopped = true;
    _cancelNodes();
}

void Lineflow::_cancelNodes()
{
    ++_generation;
    _queue.clear();
    for (auto& ports : _admissionWakes)
    {
        for (auto& slot : ports)
        {
            slot = {};
        }
    }
    _queuedBytes = 0;
    _cancelling  = _nodes.size();
    if (_cancelling == 0)
    {
        _cancelled();
        return;
    }
    QPointer<Lineflow> guard(this);
    for (auto& node : _nodes)
    {
        node->setOutputHandler({});
        node->setErrorHandler({});
        auto once = std::make_shared<bool>(false);
        node->cancel([guard, once] {
            if (*once)
            {
                return;
            }
            *once = true;
            if (guard && --guard->_cancelling == 0)
            {
                guard->_cancelled();
            }
        });
        if (!guard)
        {
            return;
        }
    }
}

void Lineflow::_cancelled()
{
    qCDebug(lineflowLogTrace) << "Cancellation acknowledged";
    _quiescent = true;
    for (auto& stage : _stages)
    {
        for (auto& input : stage.inputs)
        {
            input.pending = false;
        }
    }
    std::vector<std::function<void(QString)>> completions;
    for (auto& root : _roots)
    {
        root.active = false;
        if (root.callbacks.completed)
        {
            completions.push_back(std::move(root.callbacks.completed));
        }
        root.callbacks = {};
    }
    auto               activationReady = std::move(_activationReady);
    auto               callbacks       = std::move(_cancelCallbacks);
    auto               failure         = _failure;
    QPointer<Lineflow> guard(this);
    if (activationReady)
    {
        activationReady(failure.isEmpty() ? QString::fromLatin1("Lineflow activation cancelled") : failure);
        if (!guard)
        {
            return;
        }
    }
    if (!failure.isEmpty())
    {
        if (completions.empty())
        {
            publishError(failure);
        }
        for (auto& completed : completions)
        {
            if (!guard)
            {
                break;
            }
            completed(failure);
        }
    }
    for (auto& callback : callbacks)
    {
        callback();
    }
}
