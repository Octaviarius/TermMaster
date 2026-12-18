#include "Nodes/Tap.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDebug>
#include <QElapsedTimer>
#include <QEvent>
#include <QEventLoop>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QPointer>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <Termaster/Core/Processing/Lineflow.h>
#include <Termaster/Core/Processing/LineflowEndpoint.h>
#include <Termaster/Core/Processing/PacketStorage.h>
#include <Termaster/Core/Processing/ProcessorRegistry.h>
#include <Termaster/Core/SettingsSchema.h>
#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <stdexcept>

namespace
{
thread_local ProcessorRegistry::ExecutionContext executionContext;

Q_LOGGING_CATEGORY(registryLog, "termaster.processing.registry")
Q_LOGGING_CATEGORY(registryLogTrace, "termaster.processing.registry.trace", QtInfoMsg)

bool fail(QString* error, const QString& text)
{
    if (error)
    {
        *error = text;
    }
    return false;
}

QString owned(const QString& text)
{
    return QString(text.constData(), text.size());
}

QVariant copyValue(const QVariant& value, int depth = 0)
{
    if (depth > 64)
    {
        throw std::runtime_error("Processor configuration nesting exceeds 64");
    }

    if (value.typeId() == QMetaType::QString)
    {
        return owned(value.toString());
    }
    if (value.typeId() == QMetaType::QByteArray)
    {
        const auto bytes = value.toByteArray();
        return QByteArray(bytes.constData(), bytes.size());
    }
    if (value.typeId() == QMetaType::QVariantMap)
    {
        QVariantMap result;
        const auto  map = value.toMap();
        for (auto it = map.cbegin(); it != map.cend(); ++it)
        {
            result.insert(owned(it.key()), copyValue(it.value(), depth + 1));
        }
        return result;
    }
    if (value.typeId() == QMetaType::QVariantList || value.typeId() == QMetaType::QStringList)
    {
        QVariantList result;
        for (const auto& item : value.toList())
        {
            result.append(copyValue(item, depth + 1));
        }
        return result;
    }
    return value;
}

QVariantMap merged(QVariantMap base, const QVariantMap& layer, int depth = 0)
{
    if (depth > 64)
    {
        throw std::runtime_error("Processor configuration nesting exceeds 64");
    }

    for (auto it = layer.cbegin(); it != layer.cend(); ++it)
    {
        const auto prior = base.value(it.key());
        if (prior.typeId() == QMetaType::QVariantMap && it.value().typeId() == QMetaType::QVariantMap)
        {
            base.insert(owned(it.key()), merged(prior.toMap(), it.value().toMap(), depth + 1));
        }
        else
        {
            base.insert(owned(it.key()), copyValue(it.value(), depth + 1));
        }
    }
    return base;
}

std::optional<QVariant> schemaDefault(const QVariantMap& definition, int depth = 0)
{
    if (depth > 64)
    {
        throw std::runtime_error("Processor schema default nesting exceeds 64");
    }

    const bool explicitDefault = definition.contains("default");
    const auto value           = definition.value("default");
    const auto properties      = definition.value("properties").toMap();
    const bool object          = definition.value("type").toString() == "object" || !properties.isEmpty();
    if (!object || (explicitDefault && value.typeId() != QMetaType::QVariantMap))
    {
        return explicitDefault ? std::optional<QVariant>(copyValue(value)) : std::nullopt;
    }

    QVariantMap defaults;
    for (auto it = properties.cbegin(); it != properties.cend(); ++it)
    {
        const auto child = schemaDefault(it.value().toMap(), depth + 1);
        if (child)
        {
            defaults.insert(owned(it.key()), *child);
        }
    }
    if (!explicitDefault && defaults.isEmpty())
    {
        return std::nullopt;
    }
    return QVariant(merged(defaults, explicitDefault ? value.toMap() : QVariantMap {}));
}

QVariant parameterValue(const QVariantMap& parameters, const QString& path)
{
    QVariant value = parameters;
    for (const auto& part : path.split('/'))
    {
        if (value.typeId() != QMetaType::QVariantMap)
        {
            return {};
        }
        value = value.toMap().value(part);
    }
    return value;
}

void setParameterValue(QVariantMap& parameters, const QStringList& path, const QVariant& value, int index = 0)
{
    if (index + 1 == path.size())
    {
        parameters.insert(path[index], copyValue(value));
        return;
    }
    if (parameters.contains(path[index]) && parameters.value(path[index]).typeId() != QMetaType::QVariantMap)
    {
        throw std::invalid_argument("Inline source parameter path crosses a non-mapping value");
    }
    auto child = parameters.value(path[index]).toMap();
    setParameterValue(child, path, value, index + 1);
    parameters.insert(path[index], child);
}

/** Bind only form fields (including variant fields), leaving nested value schemas intact. */
QVariantMap parameterBindings(QVariantMap root)
{
    auto properties = root.value("properties").toMap();
    for (auto it = properties.begin(); it != properties.end(); ++it)
    {
        auto field = it.value().toMap();
        field.insert("x-settings-path", "parameters/" + field.value("x-settings-path", it.key()).toString());
        it.value() = field;
    }
    if (root.contains("properties"))
    {
        root.insert("properties", properties);
    }
    if (root.contains("oneOf"))
    {
        auto branches = root.value("oneOf").toList();
        for (auto& branch : branches)
        {
            if (branch.typeId() == QMetaType::QVariantMap)
            {
                branch = parameterBindings(branch.toMap());
            }
        }
        root.insert("oneOf", branches);
    }
    return root;
}

ProcessorRegistry::Type metadata(const ProcessorRegistry::Type& type)
{
    ProcessorRegistry::Type result;
    result.id             = owned(type.id);
    result.title          = owned(type.title);
    result.settingsSchema = QByteArray(type.settingsSchema.constData(), type.settingsSchema.size());
    result.kind           = owned(type.kind);
    result.origin         = owned(type.origin);
    result.group          = owned(type.group);
    result.inputCount     = type.inputCount;
    result.outputCount    = type.outputCount;
    for (const auto& name : type.inputNames)
    {
        result.inputNames.append(owned(name));
    }
    for (const auto& name : type.outputNames)
    {
        result.outputNames.append(owned(name));
    }
    result.defaults   = copyValue(type.defaults).toMap();
    result.editor     = copyValue(type.editor).toMap();
    result.definition = copyValue(type.definition).toMap();
    for (const auto& reference : type.references)
    {
        result.references.append(owned(reference));
    }
    result.available         = type.available;
    result.unavailableReason = owned(type.unavailableReason);
    return result;
}

QVariantMap declaredChildren(const ProcessorCatalog::Type& type)
{
    const auto direct = type.definition.value("children");
    const auto value  = direct.isValid() ? direct : type.definition.value("description").toMap().value("nodes");
    if (value.isValid() && value.typeId() != QMetaType::QVariantMap)
    {
        throw std::invalid_argument("Declared children must be a mapping");
    }
    const auto children = value.toMap();
    for (auto it = children.cbegin(); it != children.cend(); ++it)
    {
        const auto child = it.value().toMap();
        if (it.key().isEmpty() || it.key().contains('/') || it.value().typeId() != QMetaType::QVariantMap
            || child.value("id").typeId() != QMetaType::QString || child.value("id").toString().isEmpty()
            || (child.contains("configuration") && child.value("configuration").typeId() != QMetaType::QVariantMap))
        {
            throw std::invalid_argument("Invalid declared child binding");
        }
    }
    return children;
}

const QByteArray defaultSchema = R"(version: 1
type: termaster.settings-schema
description: Processor settings
content:
  type: object
  properties: {}
)";

bool validId(const QString& id)
{
    static const QRegularExpression pattern("\\A[A-Za-z0-9][A-Za-z0-9_.-]{0,127}\\z");
    return pattern.match(id).hasMatch();
}

QStringList portNames(const QStringList& supplied, int count, const QString& prefix, QStringList defaults = {})
{
    QStringList result;
    if (supplied.isEmpty())
    {
        if (!defaults.isEmpty())
        {
            return defaults;
        }
        for (int port = 0; port < count; ++port)
        {
            result.append(prefix + QString::number(port + 1));
        }
        return result;
    }
    if (supplied.size() != count)
    {
        throw std::invalid_argument("Processor port names must match the port count");
    }
    QSet<QString> seen;
    for (const auto& name : supplied)
    {
        if (name.isEmpty() || name != name.trimmed() || name.size() > 128 || name.contains(QChar::Null)
            || seen.contains(name) || std::any_of(name.cbegin(), name.cend(), [](QChar character) {
                   return character.category() == QChar::Other_Control || character.category() == QChar::Separator_Line
                       || character.category() == QChar::Separator_Paragraph;
               }))
        {
            throw std::invalid_argument(
                "Processor port names must be unique trimmed names of 1 to 128 characters without controls");
        }
        seen.insert(name);
        result.append(owned(name));
    }
    return result;
}

/** Stable GUI retirement context, independent of a registry or temporary catalog scope. */
struct CatalogOwner
{
    std::shared_ptr<QObject> context {new QObject, [](QObject* object) { object->deleteLater(); }};
    std::atomic<int>         pending = 0;
};

void retireOnOwner(std::shared_ptr<CatalogOwner> owner, std::function<void()> operation)
{
    if (owner->context->thread() == QThread::currentThread())
    {
        operation();
        return;
    }
    struct Payload
    {
        std::function<void()> operation;
    };
    auto payload = std::make_shared<Payload>();
    // Posting temporaries can survive until after the owner runs the event. They
    // retain only this core shell; its executable/entry captures are emptied on GUI.
    payload->operation.swap(operation);
    ++owner->pending;
    auto* context = owner->context.get();
    QMetaObject::invokeMethod(
        context,
        [owner = std::move(owner), payload = std::move(payload)] {
            payload->operation();
            payload->operation = {};
            --owner->pending;
        },
        Qt::QueuedConnection);
}

template <class Entry>
std::function<void()> releaseCatalogLease(std::shared_ptr<CatalogOwner> owner, std::shared_ptr<Entry> entry)
{
    return [owner = std::move(owner), entry = std::move(entry)]() mutable {
        // Empty the releasing worker's functor before its owner can observe zero.
        retireOnOwner(std::move(owner), [entry = std::move(entry)] { --entry->instances; });
    };
}

using PreparedFactory = std::function<std::shared_ptr<Processor>(const QVariantMap&, QString*)>;

std::shared_ptr<const PreparedFactory> ownerFactory(std::shared_ptr<CatalogOwner> owner, PreparedFactory callback)
{
    return std::shared_ptr<const PreparedFactory>(new PreparedFactory(std::move(callback)),
                                                  [owner = std::move(owner)](const PreparedFactory* factory) {
                                                      retireOnOwner(owner, [factory] { delete factory; });
                                                  });
}

struct Lease
{
    std::function<void()> release;
    ~Lease()
    {
        release();
    }
};

bool validLineflowNode(const ProcessorCatalog::Type& parent,
                       const QVariantMap&            node,
                       const ProcessorCatalog::Type& child,
                       QString*                      error)
{
    const auto lane   = node.value("lane", "rx").toString();
    const bool single = child.inputCount == 1 && child.outputCount == 1;
    const bool duplex = child.inputCount == 2 && child.outputCount == 2;
    if ((parent.inputCount == 1 && (!single || lane != "rx"))
        || (parent.inputCount == 2 && ((!single && !duplex) || (duplex != (lane == "duplex")))))
    {
        return fail(error, "Lineflow node port shape does not match its lane: " + node.value("name").toString());
    }
    return true;
}

class ForwardProcessor final : public Processor
{
public:
    explicit ForwardProcessor(std::shared_ptr<Processor> instance,
                              Limits                     limits      = {},
                              QStringList                inputNames  = {},
                              QStringList                outputNames = {}) :
        _instance(std::move(instance)), _limits(limits), _inputCount(_instance->inputCount()),
        _outputCount(_instance->outputCount()), _pending(size_t(_inputCount)), _inputNames(std::move(inputNames)),
        _outputNames(std::move(outputNames))
    {
        if (_inputNames.isEmpty())
        {
            for (int port = 0; port < _inputCount; ++port)
            {
                _inputNames.append(_instance->inputName(port));
            }
        }
        if (_outputNames.isEmpty())
        {
            for (int port = 0; port < _outputCount; ++port)
            {
                _outputNames.append(_instance->outputName(port));
            }
        }
        QPointer<ForwardProcessor> guard(this);
        _instance->setOutputHandler([guard](Chunk output) {
            if (!guard || guard->_stopped)
            {
                return;
            }
            if (!guard->_validOutput(output))
            {
                guard->_stop(QString::fromLatin1("Processor published an invalid output port or payload size"), {});
                return;
            }
            retainPacketBytes(output.bytes, "registry.out");
            guard->publishOutput(std::move(output));
        });
        _instance->setAdmissionHandler([guard](const Chunk& output, std::function<void()> wake) {
            if (!guard || guard->_stopped)
            {
                return Admission::Closed;
            }
            if (!guard->_validOutput(output))
            {
                guard->_stop(QString::fromLatin1("Processor published invalid output"), {});
                return Admission::Closed;
            }
            const auto generation = guard->_stopGeneration;
            return guard->admitOutput(output, [guard, generation, wake = std::move(wake)] {
                if (guard && !guard->_stopped && guard->_stopGeneration == generation && wake)
                {
                    wake();
                }
            });
        });
        _instance->setErrorHandler([guard](QString error) {
            if (guard && !guard->_stopped)
            {
                guard->_stop(owned(error.left(4096)), {});
            }
        });
    }
    ~ForwardProcessor() override
    {
        _stopped = true;
        _instance->setOutputHandler({});
        _instance->setErrorHandler({});
    }
    QString diagnostics() const override
    {
        return _instance->diagnostics();
    }
    QVariantMap configuration() const override
    {
        return copyValue(_instance->configuration()).toMap();
    }
    int inputCount() const override
    {
        return _inputCount;
    }
    int outputCount() const override
    {
        return _outputCount;
    }

    QString inputName(int port) const override
    {
        return port >= 0 && port < _inputCount ? _inputNames[port] : QString {};
    }
    QString outputName(int port) const override
    {
        return port >= 0 && port < _outputCount ? _outputNames[port] : QString {};
    }

    void activate(std::function<void(QString)> ready) override
    {
        if (_stopped)
        {
            if (ready)
            {
                ready(QString::fromLatin1("Processor is stopped"));
            }
            return;
        }
        QPointer<ForwardProcessor> guard(this);
        const auto                 generation = _stopGeneration;
        auto                       once       = std::make_shared<bool>(false);
        _instance->activate([guard, generation, once, ready = std::move(ready)](QString error) mutable {
            if (*once || !guard || guard->_stopped || guard->_stopGeneration != generation)
            {
                return;
            }
            *once = true;
            if (ready)
            {
                ready(owned(error));
            }
        });
    }

    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        if (!_stopped && (_instance->inputCount() != _inputCount || _instance->outputCount() != _outputCount))
        {
            _stop(QString::fromLatin1("Processor port counts changed after creation"), {});
            return AcceptResult::Rejected;
        }
        if (_stopped || input.port < 0 || input.port >= inputCount() || input.bytes.size() > _limits.maxBytes)
        {
            return AcceptResult::Rejected;
        }
        const auto port = size_t(input.port);
        if (_pending[port])
        {
            return AcceptResult::WouldBlock;
        }
        auto pending       = std::make_shared<Pending>();
        pending->callbacks = std::move(callbacks);
        _pending[port]     = pending;
        QPointer<ForwardProcessor> guard(this);
        retainPacketBytes(input.bytes, "registry.in");
        auto      instance = _instance;
        Callbacks routes {[guard, pending](Chunk output) {
                              if (!guard || guard->_stopped || pending->done)
                              {
                                  return;
                              }
                              if (!guard->_validOutput(output))
                              {
                                  guard->_stop(QString::fromLatin1(
                                                   "Processor returned an invalid output port or payload size"),
                                               {});
                                  return;
                              }
                              auto callback = pending->callbacks.output;
                              if (callback)
                              {
                                  retainPacketBytes(output.bytes, "registry.out");
                                  callback(std::move(output));
                              }
                          },
                          [guard, pending, port](QString error) {
                              if (!guard || guard->_stopped || pending->done)
                              {
                                  return;
                              }
                              pending->done = true;
                              guard->_pending[port].reset();
                              auto completed     = std::move(pending->callbacks.completed);
                              pending->callbacks = {};
                              if (completed)
                              {
                                  completed(owned(error.left(4096)));
                              }
                          },
                          [guard, pending](const Chunk& output, std::function<void()> wake) {
                              if (!guard || guard->_stopped || pending->done)
                              {
                                  return Admission::Closed;
                              }
                              if (!guard->_validOutput(output))
                              {
                                  guard->_stop(QString::fromLatin1("Processor returned invalid output"), {});
                                  return Admission::Closed;
                              }
                              auto admit = pending->callbacks.admit;
                              if (admit)
                              {
                                  return admit(output, [guard, pending, wake = std::move(wake)] {
                                      if (guard && !guard->_stopped && !pending->done && wake)
                                      {
                                          wake();
                                      }
                                  });
                              }
                              auto callback = pending->callbacks.output;
                              if (callback)
                              {
                                  callback(output);
                              }
                              return Admission::Accepted;
                          }};
        if (!pending->callbacks.admit)
        {
            routes.admit = {};
        }
        const auto result = instance->accept(std::move(input), std::move(routes));
        if (guard && result != AcceptResult::Accepted && _pending[port] == pending)
        {
            pending->done = true;
            _pending[port].reset();
        }
        return result;
    }
    void cancel(std::function<void()> ready) override
    {
        _stop({}, std::move(ready));
    }

private:
    struct Pending
    {
        Callbacks callbacks;
        bool      done = false;
    };
    std::shared_ptr<Processor>            _instance;
    Limits                                _limits;
    int                                   _inputCount;
    int                                   _outputCount;
    std::vector<std::shared_ptr<Pending>> _pending;
    bool                                  _stopped        = false;
    quint64                               _stopGeneration = 0;
    QStringList                           _inputNames;
    QStringList                           _outputNames;

    bool _validOutput(const Chunk& output) const
    {
        return _instance->inputCount() == _inputCount && _instance->outputCount() == _outputCount && output.port >= 0
            && output.port < _outputCount && output.bytes.size() <= _limits.maxBytes;
    }
    void _stop(QString error, std::function<void()> ready)
    {
        const auto generation = ++_stopGeneration;
        _stopped              = true;
        _instance->setOutputHandler({});
        _instance->setErrorHandler({});
        setOutputHandler({});
        if (error.isEmpty())
        {
            setErrorHandler({});
        }
        std::vector<std::function<void(QString)>> completions;
        for (auto& pending : _pending)
        {
            if (pending)
            {
                pending->done = true;
                if (!error.isEmpty() && pending->callbacks.completed)
                {
                    completions.push_back(std::move(pending->callbacks.completed));
                }
                pending->callbacks = {};
                pending.reset();
            }
        }
        QPointer<ForwardProcessor> guard(this);
        auto                       instance = _instance;
        instance->cancel([guard,
                          generation,
                          error       = std::move(error),
                          completions = std::move(completions),
                          ready       = std::move(ready)]() mutable {
            if (guard && guard->_stopGeneration == generation && !error.isEmpty())
            {
                if (completions.empty())
                {
                    guard->publishError(error);
                }
                for (auto& completed : completions)
                {
                    if (!guard || guard->_stopGeneration != generation)
                    {
                        break;
                    }
                    completed(error);
                }
            }
            if (ready)
            {
                ready();
            }
        });
    }
};
} // namespace

struct ProcessorRegistry::Lifetime
{
    std::shared_ptr<CatalogOwner> owner = std::make_shared<CatalogOwner>();
    std::mutex                    admission;
    QMap<QThread*, int>           threadInstances;
    std::atomic<int>              instances  = 0;
    std::atomic<int>              executions = 0;
    std::atomic<bool>             accepting  = true;
    bool                          draining   = false;
    bool                          finished   = false;
};

struct ProcessorRegistry::Entry
{
    QString                               owner;
    Type                                  type;
    std::shared_ptr<const SettingsSchema> schema;
    QVariantMap                           defaults;
    std::atomic<int>                      instances = 0;
    bool                                  saved     = false;
};

struct ProcessorRegistry::ProviderEntry
{
    QString          owner;
    Provider         provider;
    std::atomic<int> instances = 0;
};

ProcessorRegistry::ProcessorRegistry(QObject* parent) : QObject(parent), _lifetime(std::make_shared<Lifetime>())
{
}
ProcessorRegistry::~ProcessorRegistry() = default;

bool ProcessorRegistry::shutdown(int timeoutMs, QString* error)
{
    qCDebug(registryLogTrace) << "Shutdown drain requested timeout" << timeoutMs;
    if (error)
    {
        error->clear();
    }
    if (QThread::currentThread() != thread())
    {
        return fail(error, "Processor shutdown must use the registry thread");
    }
    if (_lifetime->draining)
    {
        return fail(error, "Processor shutdown is already in progress");
    }
    if (_lifetime->finished)
    {
        return (_lifetime->instances == 0 && _lifetime->executions == 0 && _lifetime->owner->pending == 0)
            || fail(error, "Processors or catalog retirements remain pinned after shutdown");
    }

    {
        const std::lock_guard lock(_lifetime->admission);
        _lifetime->accepting = false;
    }
    _lifetime->draining = true;
    QElapsedTimer elapsed;
    elapsed.start();
    while ((_lifetime->instances > 0 || _lifetime->executions > 0 || _lifetime->owner->pending > 0)
           && elapsed.elapsed() < std::clamp(timeoutMs, 0, 60000))
    {
        const int previous = _lifetime->instances;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, QDeadlineTimer(1));
        if (_lifetime->instances > 0 && _lifetime->instances == previous)
        {
            QThread::msleep(1);
        }
    }
    _lifetime->draining = false;
    _lifetime->finished = true;

    if (_lifetime->instances > 0 || _lifetime->executions > 0 || _lifetime->owner->pending > 0)
    {
        return fail(error,
                    "Processor shutdown timed out; " + QString::number(_lifetime->instances.load()) + " instances and "
                        + QString::number(_lifetime->executions.load()) + " executions and "
                        + QString::number(_lifetime->owner->pending.load()) + " catalog retirements remain pinned");
    }
    return true;
}

std::shared_ptr<ProcessorRegistry::Entry> ProcessorRegistry::_definitionEntry(const QString&    owner,
                                                                              const Definition& definition,
                                                                              SchemaCache*      schemas)
{
    if (!validId(definition.id) || definition.title.trimmed().isEmpty() || definition.title.size() > 256
        || definition.title.contains(QChar::Null) || !validId(definition.kind))
    {
        throw std::invalid_argument("Invalid processor definition ID, title or kind");
    }
    auto entry              = std::make_shared<Entry>();
    entry->owner            = owned(owner);
    entry->saved            = true;
    entry->type.id          = owned(definition.id);
    entry->type.title       = owned(definition.title);
    entry->type.kind        = owned(definition.kind);
    entry->type.origin      = owned(owner);
    entry->type.inputCount  = definition.inputCount;
    entry->type.outputCount = definition.outputCount;
    if (definition.inputCount < 1 || definition.inputCount > 32 || definition.outputCount < 1
        || definition.outputCount > 32)
    {
        throw std::invalid_argument("Processor port counts must be from 1 to 32");
    }
    if (definition.group.size() > 128 || definition.group.contains(QChar::Null)
        || definition.group != definition.group.trimmed())
    {
        throw std::invalid_argument("Processor group must be trimmed, at most 128 characters and contain no NUL");
    }
    entry->type.group          = owned(definition.group);
    entry->type.settingsSchema = definition.settingsSchema.isEmpty() ? defaultSchema :
                                                                       QByteArray(definition.settingsSchema.constData(),
                                                                                  definition.settingsSchema.size());
    entry->type.definition     = copyValue(definition.source).toMap();
    entry->type.editor         = copyValue(definition.editor).toMap();
    for (const auto& reference : definition.references)
    {
        if (!validId(reference))
        {
            throw std::invalid_argument("Invalid processor reference ID");
        }
        entry->type.references.append(owned(reference));
    }
    if (schemas)
    {
        entry->schema = schemas->value(entry->type.settingsSchema);
    }
    if (!entry->schema)
    {
        entry->schema = std::make_shared<const SettingsSchema>(entry->type.settingsSchema);
        if (schemas)
        {
            schemas->insert(entry->type.settingsSchema, entry->schema);
        }
    }
    for (const auto& field : entry->schema->fields())
    {
        auto value = schemaDefault(field.definition);
        if (value)
        {
            entry->defaults.insert(owned(field.key), *value);
        }
    }
    entry->defaults = merged(entry->defaults, definition.defaults);
    if (!entry->schema->validate(entry->schema->activeValues(entry->defaults)).isEmpty())
    {
        throw std::invalid_argument("Invalid processor defaults");
    }
    entry->type.defaults = entry->schema->activeValues(entry->defaults);
    if ((definition.kind == "lineflow" || definition.kind == "tap"))
    {
        const auto channels = definition.source.value("channels", 1);
        if (channels.typeId() != QMetaType::Int && channels.typeId() != QMetaType::LongLong
            && channels.typeId() != QMetaType::UInt && channels.typeId() != QMetaType::ULongLong)
        {
            throw std::invalid_argument("Lineflow channels must be 1 or 2");
        }
        if (channels.toLongLong() < 1 || channels.toLongLong() > 2)
        {
            throw std::invalid_argument("Lineflow channels must be 1 or 2");
        }
        if (definition.kind == "tap" && channels.toInt() != 1)
        {
            throw std::invalid_argument("Tap copy composition must have one channel");
        }
        entry->type.inputCount  = channels.toInt();
        entry->type.outputCount = channels.toInt();
        for (const auto& endpoint : {"initial", "final"})
        {
            if (definition.source.contains(endpoint)
                && definition.source.value(endpoint).typeId() != QMetaType::QVariantMap)
            {
                throw std::invalid_argument("Lineflow endpoint configuration must be a mapping");
            }
            if (definition.kind == "tap" && QString::fromLatin1(endpoint) == "initial")
            {
                if (definition.source.value(endpoint).toMap().value("enabled").toBool())
                {
                    throw std::invalid_argument("Tap Input has no recording settings; use Output");
                }
                continue;
            }
            if (QString::fromLatin1(endpoint) == "initial"
                && definition.source.value(endpoint).toMap().value("recordingMode").toString() == "lines")
            {
                throw std::invalid_argument("Rendered line recording is only valid at a final endpoint");
            }
            QString error;
            if (!LineflowEndpoint::resolveConfiguration(definition.source.value(endpoint).toMap(),
                                                        {},
                                                        channels.toInt(),
                                                        &error))
            {
                throw std::invalid_argument(error.toStdString());
            }
        }
        const auto nodes = definition.source.value("nodes");
        if (nodes.typeId() != QMetaType::QVariantList || nodes.toList().size() > 256)
        {
            throw std::invalid_argument("Lineflow nodes require a list of at most 256 nodes");
        }
        QSet<QString> names;
        for (const auto& value : nodes.toList())
        {
            if (value.typeId() != QMetaType::QVariantMap)
            {
                throw std::invalid_argument("Invalid Lineflow node");
            }
            const auto node = value.toMap();
            const auto name = node.value("name").toString();
            if (node.value("name").typeId() != QMetaType::QString || name.isEmpty() || name.size() > 256
                || name != name.trimmed() || name.contains(QChar::Null) || name.contains('/') || name == "@initial"
                || name == "@final" || names.contains(name))
            {
                throw std::invalid_argument("Lineflow node names must be unique and contain no slash or NUL");
            }
            names.insert(name);
            if (node.contains("type") == node.contains("reference"))
            {
                throw std::invalid_argument("Lineflow node needs exactly one type or reference");
            }
            const auto target = node.value(node.contains("type") ? "type" : "reference");
            if (target.typeId() != QMetaType::QString || !validId(target.toString()))
            {
                throw std::invalid_argument("Invalid Lineflow target ID");
            }
            if (node.contains("configuration")
                && (node.contains("reference") || node.value("configuration").typeId() != QMetaType::QVariantMap))
            {
                throw std::invalid_argument("Invalid Lineflow node configuration");
            }
            const auto lane = node.value("lane", "rx");
            if (lane.typeId() != QMetaType::QString || (lane != "rx" && lane != "tx" && lane != "duplex")
                || (entry->type.inputCount == 1 && lane != "rx"))
            {
                throw std::invalid_argument("Lineflow lane must match its channel topology");
            }
            const auto flipped = node.value("flipped", false);
            if (flipped.typeId() != QMetaType::Bool || (flipped.toBool() && lane != "duplex"))
            {
                throw std::invalid_argument("Lineflow flipped must be a boolean on a duplex node");
            }
            entry->type.references.append(owned(target.toString()));
        }
    }
    entry->type.references.removeDuplicates();
    QStringList inputDefaults;
    QStringList outputDefaults;
    if ((definition.kind == "lineflow" || definition.kind == "tap"))
    {
        inputDefaults  = entry->type.inputCount == 1 ? QStringList {"Input"} : QStringList {"Device Rx", "Terminal Tx"};
        outputDefaults = entry->type.outputCount == 1 ? QStringList {"Output"} :
                                                        QStringList {"Terminal Rx", "Device Tx"};
    }
    entry->type.inputNames  = portNames(definition.inputNames,
                                        entry->type.inputCount,
                                        QStringLiteral("Input"),
                                        inputDefaults);
    entry->type.outputNames = portNames(definition.outputNames,
                                        entry->type.outputCount,
                                        QStringLiteral("Output"),
                                        outputDefaults);
    return entry;
}

std::optional<QList<ProcessorRegistry::Definition>> ProcessorRegistry::parseDefinitions(const QVariantMap& definitions,
                                                                                        QString*           error)
{
    QMap<QString, std::shared_ptr<Entry>> entries;
    return _parseDefinitions(definitions, "validation", entries, error);
}

std::optional<QList<ProcessorRegistry::Definition>> ProcessorRegistry::_parseDefinitions(
    const QVariantMap&                     definitions,
    const QString&                         owner,
    QMap<QString, std::shared_ptr<Entry>>& entries,
    QString*                               error)
{
    if (error)
    {
        error->clear();
    }
    try
    {
        if (definitions.size() > 1024)
        {
            throw std::invalid_argument("At most 1024 processor definitions are supported");
        }
        // JSON bounds also reject opaque pointer values and deeply nested custom payloads.
        qsizetype                                 values  = 0;
        std::function<bool(const QVariant&, int)> bounded = [&](const QVariant& value, int depth) {
            if (++values > 65536 || depth > 64)
            {
                return false;
            }
            const auto type = value.typeId();
            if (type == QMetaType::QVariantMap)
            {
                for (const auto& child : value.toMap())
                {
                    if (!bounded(child, depth + 1))
                    {
                        return false;
                    }
                }
                return true;
            }
            if (type == QMetaType::QVariantList || type == QMetaType::QStringList)
            {
                for (const auto& child : value.toList())
                {
                    if (!bounded(child, depth + 1))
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
        if (!bounded(definitions, 0)
            || QJsonDocument::fromVariant(definitions).toJson(QJsonDocument::Compact).size() > 4 * 1024 * 1024)
        {
            throw std::invalid_argument("Processor definitions exceed bounds or contain unsupported values");
        }
        QList<Definition> result;
        ProcessorRegistry validation;
        SchemaCache       schemas;
        for (auto it = definitions.cbegin(); it != definitions.cend(); ++it)
        {
            if (it.value().typeId() != QMetaType::QVariantMap)
            {
                throw std::invalid_argument("Processor definition must be a mapping");
            }
            const auto map = it.value().toMap();
            if (map.value("id").typeId() != QMetaType::QString || map.value("id").toString() != it.key()
                || map.value("name").typeId() != QMetaType::QString || map.value("kind").typeId() != QMetaType::QString
                || map.value("source").typeId() != QMetaType::QVariantMap)
            {
                throw std::invalid_argument("Processor definition requires matching ID, name, kind and source mapping");
            }
            for (const auto& key : {"defaults", "editor"})
            {
                if (map.contains(key) && map.value(key).typeId() != QMetaType::QVariantMap)
                {
                    throw std::invalid_argument("Processor metadata must be a mapping");
                }
            }
            if (map.contains("settingsSchema") && map.value("settingsSchema").typeId() != QMetaType::QString)
            {
                throw std::invalid_argument("Processor schema must be YAML text");
            }
            if (map.contains("group") && map.value("group").typeId() != QMetaType::QString)
            {
                throw std::invalid_argument("Processor group must be a string");
            }
            Definition definition;
            definition.id    = it.key();
            definition.title = map.value("name").toString();
            definition.kind  = map.value("kind").toString();
            definition.group = map.value("group").toString();
            for (const auto& key : {"inputCount", "outputCount"})
            {
                const auto value = map.value(key, 1);
                if ((value.typeId() != QMetaType::Int && value.typeId() != QMetaType::UInt
                     && value.typeId() != QMetaType::LongLong && value.typeId() != QMetaType::ULongLong)
                    || value.toLongLong() < 1 || value.toLongLong() > 32)
                {
                    throw std::invalid_argument("Processor port counts must be integers from 1 to 32");
                }
            }
            for (const auto& key : {"inputNames", "outputNames"})
            {
                if (!map.contains(key))
                {
                    continue;
                }
                const auto value = map.value(key);
                if (value.typeId() != QMetaType::QStringList && value.typeId() != QMetaType::QVariantList)
                {
                    throw std::invalid_argument("Processor port names must be string lists");
                }
                QStringList names;
                for (const auto& name : value.toList())
                {
                    if (name.typeId() != QMetaType::QString)
                    {
                        throw std::invalid_argument("Processor port names must be strings");
                    }
                    names.append(name.toString());
                }
                if (QString::fromLatin1(key) == "inputNames")
                {
                    definition.inputNames = names;
                }
                else
                {
                    definition.outputNames = names;
                }
            }
            definition.inputCount     = map.value("inputCount", 1).toInt();
            definition.outputCount    = map.value("outputCount", 1).toInt();
            definition.source         = map.value("source").toMap();
            definition.defaults       = map.value("defaults").toMap();
            definition.editor         = map.value("editor").toMap();
            definition.settingsSchema = map.value("settingsSchema").toString().toUtf8();
            if (map.contains("references"))
            {
                if (map.value("references").typeId() != QMetaType::QVariantList
                    && map.value("references").typeId() != QMetaType::QStringList)
                {
                    throw std::invalid_argument("Processor references must be a list");
                }
                for (const auto& reference : map.value("references").toList())
                {
                    if (reference.typeId() != QMetaType::QString)
                    {
                        throw std::invalid_argument("Processor reference must be an ID string");
                    }
                    definition.references.append(reference.toString());
                }
            }
            entries.insert(definition.id, _definitionEntry(owner, definition, &schemas));
            result.append(std::move(definition));
        }
        if (!validation._validateGraph(entries, error))
        {
            return std::nullopt;
        }
        return result;
    }
    catch (const std::exception& exception)
    {
        fail(error, QString::fromUtf8(exception.what()));
        return std::nullopt;
    }
}

bool ProcessorRegistry::_validateGraph(const QMap<QString, std::shared_ptr<Entry>>& entries, QString* error) const
{
    QSet<QString>                      visiting;
    QMap<QString, int>                 heights;
    qsizetype                          nodes  = 0;
    std::function<int(const QString&)> height = [&](const QString& id) -> int {
        if (visiting.contains(id))
        {
            fail(error, "Processor reference cycle at: " + id);
            return -1;
        }
        if (!entries.contains(id))
        {
            return 0;
        }
        if (heights.contains(id))
        {
            return heights.value(id);
        }
        if (++nodes > 16384)
        {
            fail(error, "Processor reference graph exceeds bounds");
            return -1;
        }
        if (visiting.size() >= 16)
        {
            fail(error, "Processor reference depth exceeds 16");
            return -1;
        }
        visiting.insert(id);
        int result = 1;
        for (const auto& reference : entries.value(id)->type.references)
        {
            const int child = height(reference);
            if (child < 0)
            {
                return -1;
            }
            result = std::max(result, child + 1);
        }
        visiting.remove(id);
        if (result > 16)
        {
            fail(error, "Processor reference depth exceeds 16");
            return -1;
        }
        heights.insert(id, result);
        return result;
    };
    for (auto it = entries.cbegin(); it != entries.cend(); ++it)
    {
        if (height(it.key()) < 0)
        {
            return false;
        }
    }
    return true;
}

bool ProcessorRegistry::validatePublication(const QString&           owner,
                                            const QList<Definition>& definitions,
                                            QString*                 error) const
{
    if (error)
    {
        error->clear();
    }
    try
    {
        if (owner.isEmpty() || owner.contains(QChar::Null) || definitions.size() > 1024)
        {
            throw std::invalid_argument("Invalid processor definition owner or count");
        }
        QVariantMap serialized;
        for (const auto& definition : definitions)
        {
            if (serialized.contains(definition.id))
            {
                throw std::invalid_argument("Duplicate processor definition ID");
            }
            QVariantList references;
            for (const auto& reference : definition.references)
            {
                references.append(reference);
            }
            serialized.insert(definition.id,
                              QVariantMap {
                                  {            "id",                                definition.id},
                                  {          "name",                             definition.title},
                                  {          "kind",                              definition.kind},
                                  {         "group",                             definition.group},
                                  {        "source",                            definition.source},
                                  {    "inputCount",                        definition.inputCount},
                                  {   "outputCount",                       definition.outputCount},
                                  {    "inputNames",                        definition.inputNames},
                                  {   "outputNames",                       definition.outputNames},
                                  {      "defaults",                          definition.defaults},
                                  {        "editor",                            definition.editor},
                                  {"settingsSchema", QString::fromUtf8(definition.settingsSchema)},
                                  {    "references",                                   references}
            });
        }
        return validatePublicationDraft(owner, serialized, error);
    }
    catch (const std::exception& exception)
    {
        return fail(error, QString::fromUtf8(exception.what()));
    }
    catch (...)
    {
        return fail(error, "Processor publication validation failed with an unknown exception");
    }
}

bool ProcessorRegistry::validatePublicationDraft(const QString&     owner,
                                                 const QVariantMap& definitions,
                                                 QString*           error) const
{
    if (error)
    {
        error->clear();
    }
    try
    {
        if (owner.isEmpty() || owner.contains(QChar::Null))
        {
            throw std::invalid_argument("Invalid processor definition owner");
        }
        QMap<QString, std::shared_ptr<Entry>> replacements;
        if (!_parseDefinitions(definitions, owner, replacements, error))
        {
            return false;
        }
        auto entries = _entries;
        for (auto it = entries.begin(); it != entries.end();)
        {
            if (it.value()->saved && it.value()->owner == owner)
            {
                it = entries.erase(it);
            }
            else
            {
                ++it;
            }
        }
        for (auto it = replacements.cbegin(); it != replacements.cend(); ++it)
        {
            if (entries.contains(it.key()))
            {
                throw std::invalid_argument(("Duplicate processor ID: " + it.key()).toStdString());
            }
            const auto entry    = it.value();
            const auto provider = _providers.value(entry->type.kind);
            if (provider && provider->provider.validate)
            {
                ++provider->instances;
                const auto release = qScopeGuard([provider] { --provider->instances; });
                const bool valid   = provider->provider.validate(entry->type.definition, error);
                if (error)
                {
                    *error = owned(*error);
                }
                if (!valid)
                {
                    return false;
                }
            }
            entries.insert(it.key(), entry);
        }
        if (!_validateGraph(entries, error))
        {
            return false;
        }
        for (const auto& entry : entries)
        {
            if (!entry->saved || (entry->type.kind != "lineflow" && entry->type.kind != "tap"))
            {
                continue;
            }
            for (const auto& value : entry->type.definition.value("nodes").toList())
            {
                const auto node   = value.toMap();
                const auto target = entries.value(node.value(node.contains("type") ? "type" : "reference").toString());
                if (!target)
                {
                    continue;
                }
                if (!validLineflowNode(entry->type, node, target->type, error))
                {
                    return false;
                }
                const auto effective = target->schema->activeValues(
                    merged(target->defaults, node.value("configuration").toMap()));
                const auto errors = target->schema->validate(effective);
                if (!errors.isEmpty())
                {
                    return fail(error,
                                "Invalid Lineflow node configuration: " + entry->type.id + '/'
                                    + node.value("name").toString() + ": " + errors.first().message);
                }
            }
        }
        return true;
    }
    catch (const std::exception& exception)
    {
        return fail(error, QString::fromUtf8(exception.what()));
    }
    catch (...)
    {
        return fail(error, "Processor publication validation failed with an unknown exception");
    }
}

bool ProcessorRegistry::publishDefinitions(const QString& owner, const QList<Definition>& definitions, QString* error)
{
    qCDebug(registryLogTrace) << "Definitions publication requested count" << definitions.size();
    if (!validatePublication(owner, definitions, error))
    {
        return false;
    }
    // Construct everything before replacing the observable catalog.
    QMap<QString, std::shared_ptr<Entry>> replacements;
    try
    {
        SchemaCache schemas;
        for (const auto& definition : definitions)
        {
            replacements.insert(definition.id, _definitionEntry(owner, definition, &schemas));
        }
    }
    catch (const std::exception& exception)
    {
        return fail(error, QString::fromUtf8(exception.what()));
    }
    for (auto it = _entries.begin(); it != _entries.end();)
    {
        if (it.value()->saved && it.value()->owner == owner)
        {
            _retired.append(it.value());
            it = _entries.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (auto it = replacements.begin(); it != replacements.end(); ++it)
    {
        _entries.insert(it.key(), it.value());
    }
    _retired.removeIf([](const auto& entry) { return entry->instances == 0; });
    emit changed();
    return true;
}

std::unique_ptr<ProcessorRegistry> ProcessorRegistry::scoped(const QVariantMap& definitions,
                                                             QString*           error,
                                                             bool               replaceSaved) const
{
    const auto parsed = parseDefinitions(definitions, error);
    if (!parsed)
    {
        return {};
    }
    for (const auto& definition : *parsed)
    {
        if (_entries.contains(definition.id) && (!replaceSaved || !_entries.value(definition.id)->saved))
        {
            fail(error, "Duplicate processor ID: " + definition.id);
            return {};
        }
    }

    auto result        = std::make_unique<ProcessorRegistry>();
    result->_lifetime  = _lifetime;
    result->_entries   = _entries;
    result->_providers = _providers;
    const auto pin     = [&result](const auto& entries) {
        for (const auto& entry : entries)
        {
            auto lease     = std::make_shared<Lease>();
            lease->release = releaseCatalogLease(result->_lifetime->owner, entry);
            ++entry->instances;
            result->_scopeLeases.append(std::move(lease));
        }
    };
    pin(result->_entries);
    pin(result->_providers);
    if (replaceSaved)
    {
        for (const auto& definition : *parsed)
        {
            result->_entries.remove(definition.id);
        }
    }
    if (!result->publishDefinitions("terminal.inplace", *parsed, error))
    {
        return {};
    }
    return result;
}

void ProcessorRegistry::registerType(const QString& owner, Type type)
{
    if (!type.create || type.settingsSchema.isEmpty() || _entries.contains(type.id))
    {
        throw std::invalid_argument("Processor registration requires a unique ID and factory");
    }
    Definition definition {type.id,
                           type.title,
                           type.kind,
                           type.definition,
                           type.settingsSchema,
                           type.defaults,
                           type.editor,
                           type.references,
                           type.group,
                           type.inputCount,
                           type.outputCount,
                           type.inputNames,
                           type.outputNames};
    auto       entry = _definitionEntry(owner, definition);
    if (owner.isEmpty() || owner.contains(QChar::Null))
    {
        throw std::invalid_argument("Invalid processor owner");
    }
    entry->saved             = false;
    entry->type.create       = std::move(type.create);
    entry->type.bindChildren = std::move(type.bindChildren);
    for (const auto& child : declaredChildren(entry->type))
    {
        entry->type.references.append(child.toMap().value("id").toString());
    }
    entry->type.references.removeDuplicates();
    auto entries = _entries;
    entries.insert(entry->type.id, entry);
    QString error;
    if (!_validateGraph(entries, &error))
    {
        throw std::invalid_argument(error.toStdString());
    }
    _entries = std::move(entries);
    emit changed();
}

bool ProcessorRegistry::unregisterType(const QString& owner, const QString& id, QString* error)
{
    if (error)
    {
        error->clear();
    }
    const auto entry = _entries.value(id);
    if (!entry || entry->owner != owner || entry->saved)
    {
        return fail(error, "Processor type is not registered to this owner");
    }
    if (entry->instances)
    {
        return fail(error, "Processor type still has prepared or live instances: " + id);
    }
    _entries.remove(id);
    emit changed();
    return true;
}

void ProcessorRegistry::registerProvider(const QString& owner, const QString& id, Provider provider)
{
    if (owner.isEmpty() || owner.contains(QChar::Null) || !validId(id) || id == "native" || id == "lineflow"
        || id == "tap" || !provider.prepare || _providers.contains(id))
    {
        throw std::invalid_argument("Processor provider requires valid owner, unique kind and preparation callback");
    }
    auto entry      = std::make_shared<ProviderEntry>();
    entry->owner    = owned(owner);
    entry->provider = std::move(provider);
    _providers.insert(owned(id), std::move(entry));
    emit changed();
}

std::shared_ptr<const ProcessorCatalog::SourceTools> ProcessorRegistry::sourceTools(const QString& kind) const
{
    const auto entry = _providers.value(kind);
    if (!entry || !entry->provider.sourceTools)
    {
        return {};
    }
    ++entry->instances;
    return std::shared_ptr<const ProcessorCatalog::SourceTools>(new ProcessorCatalog::SourceTools(
                                                                    *entry->provider.sourceTools),
                                                                [entry](const ProcessorCatalog::SourceTools* tools) {
                                                                    delete tools;
                                                                    --entry->instances;
                                                                });
}

QStringList ProcessorRegistry::sourceKinds() const
{
    QStringList result;
    for (auto it = _providers.cbegin(); it != _providers.cend(); ++it)
    {
        if (it.value()->provider.sourceTools)
        {
            result.append(it.key());
        }
    }
    return result;
}

QString ProcessorRegistry::sourceKind(const QString& id) const
{
    const auto metadata = type(id);
    if (!metadata)
    {
        return {};
    }
    const auto kind = metadata->editor.value("sourceKind", metadata->kind).toString();
    return _providers.contains(kind) && _providers.value(kind)->provider.sourceTools ? kind : QString {};
}

bool ProcessorRegistry::unregisterProvider(const QString& owner, const QString& id, QString* error)
{
    if (error)
    {
        error->clear();
    }
    const auto entry = _providers.value(id);
    if (!entry || entry->owner != owner)
    {
        return fail(error, "Processor provider is not registered to this owner");
    }
    _retiredProviders.append(entry);
    _providers.remove(id);
    _retiredProviders.removeIf([](const auto& retired) { return retired->instances == 0; });
    emit changed();
    return true;
}

bool ProcessorRegistry::canRemoveOwner(const QString& owner, QString* error) const
{
    if (error)
    {
        error->clear();
    }
    auto busy = [&](const auto& entries) {
        for (const auto& entry : entries)
        {
            if (entry->owner == owner && entry->instances)
            {
                return true;
            }
        }
        return false;
    };
    if (busy(_entries) || busy(_retired) || busy(_providers) || busy(_retiredProviders))
    {
        return fail(error, "Processor owner still has prepared or live instances: " + owner);
    }
    return true;
}

bool ProcessorRegistry::removeOwner(const QString& owner, QString* error)
{
    qCDebug(registryLogTrace) << "Owner removal requested";
    if (!canRemoveOwner(owner, error))
    {
        return false;
    }
    for (auto it = _entries.begin(); it != _entries.end();)
    {
        if (it.value()->owner == owner)
        {
            it = _entries.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (auto it = _providers.begin(); it != _providers.end();)
    {
        if (it.value()->owner == owner)
        {
            it = _providers.erase(it);
        }
        else
        {
            ++it;
        }
    }
    _retired.removeIf([&](const auto& entry) { return entry->owner == owner || entry->instances == 0; });
    _retiredProviders.removeIf([&](const auto& entry) { return entry->owner == owner || entry->instances == 0; });
    emit changed();
    return true;
}

bool ProcessorRegistry::_available(const QString& id, QSet<QString>& visiting, QString* error) const
{
    QMap<QString, QString>                 results;
    qsizetype                              visits = 0;
    std::function<QString(const QString&)> check  = [&](const QString& key) -> QString {
        if (results.contains(key))
        {
            return results.value(key);
        }
        if (++visits > 16384 || visiting.size() >= 16)
        {
            return QStringLiteral("Processor availability graph exceeds bounds");
        }
        const auto entry = _entries.value(key);
        if (!entry)
        {
            return "Unavailable processor: " + key;
        }
        if (visiting.contains(key))
        {
            return "Processor reference cycle: " + key;
        }
        QString problem;
        if (entry->saved && (entry->type.kind != "lineflow" && entry->type.kind != "tap"))
        {
            const auto provider = _providers.value(entry->type.kind);
            if (!provider)
            {
                problem = "Unavailable processor provider: " + entry->type.kind;
            }
            else if (provider->provider.validate)
            {
                ++provider->instances;
                const auto release = qScopeGuard([provider] { --provider->instances; });
                try
                {
                    const bool valid = provider->provider.validate(entry->type.definition, &problem);
                    problem          = valid ? QString {} : owned(problem);
                    if (!valid && problem.isEmpty())
                    {
                        problem = "Invalid processor source: " + key;
                    }
                }
                catch (const std::exception& exception)
                {
                    problem = "Processor source validation failed: " + QString::fromUtf8(exception.what());
                }
                catch (...)
                {
                    problem = "Processor source validation failed with an unknown exception";
                }
            }
        }
        if (problem.isEmpty() && entry->saved && (entry->type.kind == "lineflow" || entry->type.kind == "tap"))
        {
            for (const auto& value : entry->type.definition.value("nodes").toList())
            {
                const auto node   = value.toMap();
                const auto target = _entries.value(node.value(node.contains("type") ? "type" : "reference").toString());
                if (!target)
                {
                    continue;
                }
                if (!validLineflowNode(entry->type, node, target->type, &problem))
                {
                    break;
                }
                const auto effective = target->schema->activeValues(
                    merged(target->defaults, node.value("configuration").toMap()));
                const auto errors = target->schema->validate(effective);
                if (!errors.isEmpty())
                {
                    problem = "Invalid Lineflow node configuration: " + node.value("name").toString() + ": "
                            + errors.first().message;
                    break;
                }
            }
        }
        if (problem.isEmpty())
        {
            visiting.insert(key);
            for (const auto& reference : entry->type.references)
            {
                problem = check(reference);
                if (!problem.isEmpty())
                {
                    break;
                }
            }
            visiting.remove(key);
        }
        results.insert(key, problem);
        return problem;
    };
    const auto problem = check(id);
    if (!problem.isEmpty())
    {
        return fail(error, problem);
    }
    return true;
}

QList<ProcessorRegistry::Type> ProcessorRegistry::types() const
{
    QList<Type> result;
    for (auto it = _entries.cbegin(); it != _entries.cend(); ++it)
    {
        result.append(*type(it.key()));
    }
    return result;
}

std::optional<ProcessorRegistry::Type> ProcessorRegistry::type(const QString& id) const
{
    const auto entry = _entries.value(id);
    if (!entry)
    {
        return std::nullopt;
    }
    auto          result = metadata(entry->type);
    QSet<QString> visiting;
    result.available = _available(id, visiting, &result.unavailableReason);
    return result;
}

std::optional<QVariantMap> ProcessorRegistry::resolveConfiguration(const QString&     id,
                                                                   const QVariantMap& stored,
                                                                   const QVariantMap& overrides,
                                                                   QString*           error) const
{
    if (error)
    {
        error->clear();
    }
    const auto entry = _entries.value(id);
    if (!entry)
    {
        fail(error, "Unknown processor type: " + id);
        return std::nullopt;
    }
    try
    {
        QSet<QString>                                                                      visiting;
        int                                                                                count = 0;
        std::function<std::optional<QVariantMap>(const QString&, const QVariantMap&, int)> resolve;
        resolve = [&](const QString& target, const QVariantMap& values, int depth) -> std::optional<QVariantMap> {
            if (depth > 16 || ++count > 256 || visiting.contains(target))
            {
                fail(error, "Declared child configuration exceeds expansion limits or contains a cycle");
                return std::nullopt;
            }
            const auto current = _entries.value(target);
            if (!current)
            {
                fail(error, "Unknown child processor: " + target);
                return std::nullopt;
            }
            visiting.insert(target);
            const auto  leave        = qScopeGuard([&] { visiting.remove(target); });
            auto        own          = merged(current->defaults, values);
            const auto  declarations = declaredChildren(current->type);
            QVariantMap children;
            if (!declarations.isEmpty())
            {
                if (own.contains("children") && own.value("children").typeId() != QMetaType::QVariantMap)
                {
                    fail(error, "Child overrides must be a mapping");
                    return std::nullopt;
                }
                children = own.take("children").toMap();
                for (auto it = children.cbegin(); it != children.cend(); ++it)
                {
                    if (!declarations.contains(it.key()) || it.value().typeId() != QMetaType::QVariantMap)
                    {
                        fail(error, "Unknown child alias or invalid override: " + it.key());
                        return std::nullopt;
                    }
                }
                for (auto it = declarations.cbegin(); it != declarations.cend(); ++it)
                {
                    const auto declaration = it.value().toMap();
                    const auto child       = resolve(declaration.value("id").toString(),
                                                     merged(declaration.value("configuration").toMap(),
                                                            children.value(it.key()).toMap()),
                                                     depth + 1);
                    if (!child)
                    {
                        return std::nullopt;
                    }
                    children.insert(it.key(), *child);
                }
            }
            auto       effective = current->schema->activeValues(own);
            const auto errors    = current->schema->validate(effective);
            if (!errors.isEmpty())
            {
                fail(error,
                     "Invalid processor configuration at " + errors.first().path + ": " + errors.first().message);
                return std::nullopt;
            }
            if (!declarations.isEmpty())
            {
                effective.insert("children", children);
            }
            return effective;
        };
        return resolve(id, merged(stored, overrides), 1);
    }
    catch (const std::exception& exception)
    {
        fail(error, QString::fromUtf8(exception.what()));
        return std::nullopt;
    }
}

bool ProcessorRegistry::validateConfiguration(const QString& id, const QVariantMap& configuration, QString* error) const
{
    return resolveConfiguration(id, configuration, {}, error).has_value();
}

std::optional<QList<ProcessorRegistry::PropertyNode>> ProcessorRegistry::properties(
    const QString&     id,
    const QVariantMap& storedConfiguration,
    const QVariantMap& overrides,
    QString*           error) const
{
    if (error)
    {
        error->clear();
    }
    try
    {
        qsizetype                                 values  = 0;
        std::function<bool(const QVariant&, int)> bounded = [&](const QVariant& value, int depth) {
            if (++values > 65536 || depth > 64)
            {
                return false;
            }
            if (value.typeId() == QMetaType::QVariantMap)
            {
                for (const auto& child : value.toMap())
                {
                    if (!bounded(child, depth + 1))
                    {
                        return false;
                    }
                }
            }
            else if (value.typeId() == QMetaType::QVariantList || value.typeId() == QMetaType::QStringList)
            {
                for (const auto& child : value.toList())
                {
                    if (!bounded(child, depth + 1))
                    {
                        return false;
                    }
                }
            }
            else
            {
                const auto type = value.typeId();
                return !value.isValid() || type == QMetaType::QString || type == QMetaType::QByteArray
                    || type == QMetaType::Bool || type == QMetaType::Int || type == QMetaType::UInt
                    || type == QMetaType::LongLong || type == QMetaType::ULongLong || type == QMetaType::Double;
            }
            return true;
        };
        if (!bounded(storedConfiguration, 0) || !bounded(overrides, 0)
            || QJsonDocument::fromVariant(storedConfiguration).toJson(QJsonDocument::Compact).size()
                       + QJsonDocument::fromVariant(overrides).toJson(QJsonDocument::Compact).size()
                   > 4 * 1024 * 1024)
        {
            fail(error, "Processor property configuration exceeds bounds");
            return std::nullopt;
        }
        struct Tree
        {
            std::shared_ptr<Entry> entry;
            QString                name;
            QVariantMap            base;
            QStringList            paths;
            std::vector<Tree>      children;
            bool                   composite        = false;
            int                    endpointChannels = 0;
        };
        qsizetype                                                                   expandedBytes = 0;
        QSet<QString>                                                               visiting;
        int                                                                         count = 0;
        std::function<std::optional<Tree>(const QString&, const QVariantMap&, int)> expand;
        expand = [&](const QString& target, const QVariantMap& stored, int depth) -> std::optional<Tree> {
            if (++count > 256 || depth > 16)
            {
                fail(error, "Processor property expansion exceeds 256 nodes or depth 16");
                return std::nullopt;
            }
            if (visiting.contains(target))
            {
                fail(error, "Processor property reference cycle: " + target);
                return std::nullopt;
            }
            const auto entry = _entries.value(target);
            if (!entry)
            {
                fail(error, "Unavailable processor property type: " + target);
                return std::nullopt;
            }
            const auto base = resolveConfiguration(target, stored, {}, error);
            if (!base)
            {
                return std::nullopt;
            }
            expandedBytes += QJsonDocument::fromVariant(*base).toJson(QJsonDocument::Compact).size();
            if (expandedBytes > 4 * 1024 * 1024)
            {
                fail(error, "Processor expanded property configuration exceeds 4 MiB");
                return std::nullopt;
            }
            Tree tree;
            tree.entry     = entry;
            tree.base      = *base;
            tree.composite = entry->saved && (entry->type.kind == "lineflow" || entry->type.kind == "tap");
            visiting.insert(target);
            const auto leave = qScopeGuard([&] { visiting.remove(target); });
            if (!tree.composite)
            {
                const auto declarations = declaredChildren(entry->type);
                for (auto it = declarations.cbegin(); it != declarations.cend(); ++it)
                {
                    const auto definition = it.value().toMap();
                    auto       child      = expand(definition.value("id").toString(),
                                                   merged(definition.value("configuration").toMap(),
                                                          tree.base.value("children").toMap().value(it.key()).toMap()),
                                                   depth + 1);
                    if (!child)
                    {
                        return std::nullopt;
                    }
                    child->name = it.key();
                    tree.children.push_back(std::move(*child));
                }
                return tree;
            }
            for (const auto& endpoint : {"initial", "final"})
            {
                if (entry->type.kind == "tap" && QString::fromLatin1(endpoint) == "initial")
                {
                    continue;
                }
                if (++count > 256)
                {
                    fail(error, "Processor property expansion exceeds 256 nodes");
                    return std::nullopt;
                }
                Tree child;
                child.name              = '@' + QString::fromLatin1(endpoint);
                child.entry             = std::make_shared<Entry>();
                child.entry->type.id    = child.name;
                const bool initial      = QString::fromLatin1(endpoint) == "initial";
                child.entry->type.title = entry->type.inputCount == 2 ?
                                              (initial ? QStringLiteral("Device") : QStringLiteral("Terminal")) :
                                              (initial ? QStringLiteral("Input") : QStringLiteral("Output"));
                child.entry->type.settingsSchema = LineflowEndpoint::settingsSchema(entry->type.inputCount,
                                                                                    entry->type.inputCount == 2
                                                                                        && QString::fromLatin1(endpoint)
                                                                                               == "final");
                child.entry->schema    = std::make_shared<const SettingsSchema>(child.entry->type.settingsSchema);
                child.entry->defaults  = LineflowEndpoint::defaults(entry->type.inputCount);
                child.base             = entry->type.definition.value(endpoint).toMap();
                child.endpointChannels = entry->type.inputCount;
                tree.paths.append(child.name);
                tree.children.push_back(std::move(child));
            }
            for (const auto& value : entry->type.definition.value("nodes").toList())
            {
                const auto node    = value.toMap();
                const auto childId = node.value(node.contains("type") ? "type" : "reference").toString();
                auto       child   = expand(childId, node.value("configuration").toMap(), depth + 1);
                if (!child)
                {
                    return std::nullopt;
                }
                child->name = node.value("name").toString();
                if (child->composite)
                {
                    for (const auto& path : child->paths)
                    {
                        tree.paths.append(child->name + '/' + path);
                    }
                }
                else
                {
                    tree.paths.append(child->name);
                }
                tree.children.push_back(std::move(*child));
            }
            const int finalIndex    = entry->type.kind == "tap" ? 0 : 1;
            auto      finalEndpoint = std::move(tree.children[finalIndex]);
            tree.children.erase(tree.children.begin() + finalIndex);
            tree.children.push_back(std::move(finalEndpoint));
            return tree;
        };
        const auto tree = expand(id, storedConfiguration, 1);
        if (!tree)
        {
            return std::nullopt;
        }
        QList<PropertyNode>                                                                      result;
        qsizetype                                                                                bytes = 0;
        std::function<bool(const Tree&, const QString&, const QVariantMap&, const QVariantMap&)> collect;
        collect = [&](const Tree&        node,
                      const QString&     path,
                      const QVariantMap& inheritedOverrides,
                      const QVariantMap& effectiveOverrides) {
            if (!node.composite)
            {
                auto inherited = node.entry->schema->activeValues(
                    merged(merged(node.entry->defaults, node.base), inheritedOverrides));
                auto effective = node.entry->schema->activeValues(
                    merged(merged(node.entry->defaults, node.base), effectiveOverrides));
                QVariantMap inheritedChildren;
                QVariantMap effectiveChildren;
                if (!node.children.empty())
                {
                    const auto aliases = declaredChildren(node.entry->type);
                    for (const auto& layer : {inherited, effective})
                    {
                        if (!layer.contains("children"))
                        {
                            continue;
                        }
                        if (layer.value("children").typeId() != QMetaType::QVariantMap)
                        {
                            return fail(error, "Child overrides must be a mapping");
                        }
                        const auto values = layer.value("children").toMap();
                        for (auto it = values.cbegin(); it != values.cend(); ++it)
                        {
                            if (!aliases.contains(it.key()) || it.value().typeId() != QMetaType::QVariantMap)
                            {
                                return fail(error, "Unknown child alias or invalid override: " + it.key());
                            }
                        }
                    }
                    inheritedChildren = inherited.take("children").toMap();
                    effectiveChildren = effective.take("children").toMap();
                }
                for (const auto& configuration : {inherited, effective})
                {
                    if (node.endpointChannels
                        && !LineflowEndpoint::resolveConfiguration(configuration, {}, node.endpointChannels, error))
                    {
                        return false;
                    }
                    const auto errors = node.entry->schema->validate(configuration);
                    if (!errors.isEmpty())
                    {
                        return fail(error,
                                    "Invalid processor property configuration at " + path + ": "
                                        + errors.first().message);
                    }
                }
                auto        descriptor = node.entry->type.settingsSchema;
                QVariantMap editor;
                if (!node.entry->saved && node.entry->type.editor.value("inlineCode").toBool())
                {
                    const auto tools = sourceTools(sourceKind(node.entry->type.id));
                    if (tools && tools->inlineDefinition)
                    {
                        const auto materialize = [&](QVariantMap& configuration) {
                            auto definition = tools->inlineDefinition(node.entry->type.id,
                                                                      node.entry->type.title,
                                                                      node.entry->type.inputCount,
                                                                      configuration);
                            if (!bounded(definition, 0)
                                || QJsonDocument::fromVariant(definition).toJson(QJsonDocument::Compact).size()
                                       > 4 * 1024 * 1024)
                            {
                                throw std::invalid_argument("Inline source property metadata exceeds bounds");
                            }
                            if (definition.value("settingsSchema").typeId() != QMetaType::QString
                                || (definition.contains("defaults")
                                    && definition.value("defaults").typeId() != QMetaType::QVariantMap))
                            {
                                throw std::invalid_argument(
                                    "Inline source property schema must be text and defaults a mapping");
                            }
                            editor                           = copyValue(definition.value("editor")).toMap();
                            const auto           schemaBytes = definition.value("settingsSchema").toString().toUtf8();
                            const SettingsSchema schema(schemaBytes);
                            auto                 envelope = SettingsSchema::parseValue(schemaBytes).toMap();
                            if (configuration.contains("parameters")
                                && configuration.value("parameters").typeId() != QMetaType::QVariantMap)
                            {
                                throw std::invalid_argument("Inline source parameters must be a mapping");
                            }
                            auto        parameters = merged(definition.value("defaults").toMap(),
                                                            configuration.value("parameters").toMap());
                            QVariantMap document;
                            for (const auto& field : schema.fields())
                            {
                                const auto validateDefault = [&](const QVariant& value) {
                                    auto              defaultEnvelope = envelope;
                                    auto              root            = envelope.value("content").toMap();
                                    const QVariantMap properties {
                                        {field.key, field.definition}
                                    };
                                    QVariantMap defaultRoot {
                                        {      "type",   "object"},
                                        {"properties", properties}
                                    };
                                    for (const auto& key : {"definitions", "$defs", "x-groups"})
                                    {
                                        if (root.contains(key))
                                        {
                                            defaultRoot.insert(key, root.value(key));
                                        }
                                    }
                                    defaultEnvelope.insert("content", defaultRoot);
                                    const SettingsSchema defaultSchema(SettingsSchema::serializeValue(defaultEnvelope));
                                    const auto           errors = defaultSchema.validate({
                                        {field.key, value}
                                    });
                                    if (!errors.isEmpty())
                                    {
                                        throw std::invalid_argument(("Invalid inline source parameter default at "
                                                                     + field.settingsPath + ": "
                                                                     + errors.first().message)
                                                                        .toStdString());
                                    }
                                };
                                const auto schemaValue = schemaDefault(field.definition);
                                if (schemaValue)
                                {
                                    validateDefault(*schemaValue);
                                }
                                const auto providerValue = parameterValue(definition.value("defaults").toMap(),
                                                                          field.settingsPath);
                                if (providerValue.isValid())
                                {
                                    validateDefault(providerValue);
                                }
                                auto value = parameterValue(parameters, field.settingsPath);
                                if (!value.isValid())
                                {
                                    const auto fallback = schemaDefault(field.definition);
                                    if (fallback)
                                    {
                                        value = *fallback;
                                        setParameterValue(parameters, field.settingsPath.split('/'), value);
                                    }
                                }
                                if (value.isValid())
                                {
                                    document.insert(field.key, value);
                                }
                            }
                            const auto errors = schema.validate(schema.activeValues(document));
                            if (!errors.isEmpty())
                            {
                                throw std::invalid_argument(("Invalid inline source parameters at "
                                                             + errors.first().path + ": " + errors.first().message)
                                                                .toStdString());
                            }
                            configuration.insert("parameters", parameters);
                            envelope.insert("content", parameterBindings(envelope.value("content").toMap()));
                            const auto           result = SettingsSchema::serializeValue(envelope);
                            const SettingsSchema checked(result);
                            return result;
                        };
                        materialize(inherited);
                        descriptor = materialize(effective);
                    }
                }
                bytes += descriptor.size() + QJsonDocument::fromVariant(editor).toJson(QJsonDocument::Compact).size()
                       + QJsonDocument::fromVariant(inherited).toJson(QJsonDocument::Compact).size()
                       + QJsonDocument::fromVariant(effective).toJson(QJsonDocument::Compact).size()
                       + path.size() * qsizetype(sizeof(QChar));
                if (bytes > 4 * 1024 * 1024)
                {
                    return fail(error, "Processor property metadata exceeds 4 MiB");
                }
                result.append({owned(path),
                               owned(node.entry->type.id),
                               owned(node.entry->type.title),
                               QByteArray(descriptor.constData(), descriptor.size()),
                               inherited,
                               effective,
                               editor});
                for (const auto& child : node.children)
                {
                    const auto childPath = (path.isEmpty() ? QString {} : path + '/') + "children/" + child.name;
                    if (!collect(child,
                                 childPath,
                                 inheritedChildren.value(child.name).toMap(),
                                 effectiveChildren.value(child.name).toMap()))
                    {
                        return false;
                    }
                }
                return true;
            }
            const auto defaults  = node.base.value("overrides").toMap();
            const auto inherited = merged(defaults, inheritedOverrides);
            const auto effective = merged(defaults, effectiveOverrides);
            for (const auto& values : {inherited, effective})
            {
                for (auto it = values.cbegin(); it != values.cend(); ++it)
                {
                    if (!node.paths.contains(it.key()) || it.value().typeId() != QMetaType::QVariantMap)
                    {
                        return fail(error, "Unknown processor occurrence or invalid override map: " + it.key());
                    }
                }
                auto configuration = node.base;
                configuration.insert("overrides", values);
                const auto errors = node.entry->schema->validate(configuration);
                if (!errors.isEmpty())
                {
                    return fail(error, "Invalid composite processor property configuration: " + errors.first().message);
                }
            }
            const auto childOverrides = [](const Tree& child, const QVariantMap& values) {
                if (!child.composite)
                {
                    return values.value(child.name).toMap();
                }
                QVariantMap result;
                const auto  prefix = child.name + '/';
                for (auto it = values.cbegin(); it != values.cend(); ++it)
                {
                    if (it.key().startsWith(prefix))
                    {
                        result.insert(it.key().mid(prefix.size()), it.value());
                    }
                }
                return result;
            };
            for (const auto& child : node.children)
            {
                const auto childPath = path.isEmpty() ? child.name : path + '/' + child.name;
                if (!collect(child, childPath, childOverrides(child, inherited), childOverrides(child, effective)))
                {
                    return false;
                }
            }
            return true;
        };
        if (!collect(*tree, {}, {}, overrides))
        {
            return std::nullopt;
        }
        return result;
    }
    catch (const std::exception& exception)
    {
        fail(error, "Processor property expansion failed: " + QString::fromUtf8(exception.what()));
        return std::nullopt;
    }
}

QStringList ProcessorRegistry::Prepared::inputNames() const
{
    return _inputNames;
}
QStringList ProcessorRegistry::Prepared::outputNames() const
{
    return _outputNames;
}

int ProcessorRegistry::Prepared::inputCount() const
{
    return _inputCount;
}
int ProcessorRegistry::Prepared::outputCount() const
{
    return _outputCount;
}

Processor::Limits ProcessorRegistry::Prepared::limits() const
{
    return _limits;
}

int ProcessorRegistry::Prepared::activeInstancesOnCurrentThread() const
{
    return _activeInstancesOnCurrentThread();
}

std::shared_ptr<const void> ProcessorRegistry::Prepared::retainExecution(QString* error) const
{
    return _retainExecution(error);
}

QVariantMap ProcessorRegistry::Prepared::configuration() const
{
    return _configuration;
}
ProcessorRegistry::ExecutionContext ProcessorRegistry::currentExecution()
{
    return executionContext;
}

std::shared_ptr<Processor> ProcessorRegistry::Prepared::instantiate(const QVariantMap& overrides,
                                                                    QString*           error,
                                                                    const QString&     directory) const
{
    const bool root = executionContext.id.isEmpty();
    if (root)
    {
        executionContext = {QUuid::createUuid().toString(QUuid::WithoutBraces), directory};
    }
    const auto executionScope = qScopeGuard([root] {
        if (root)
        {
            executionContext = {};
        }
    });
    if (error)
    {
        error->clear();
    }
    try
    {
        return (*_instantiate)(overrides, error);
    }
    catch (const std::exception& exception)
    {
        fail(error, QString::fromUtf8(exception.what()));
        return {};
    }
    catch (...)
    {
        fail(error, "Processor instantiation failed with an unknown exception");
        return {};
    }
}

std::shared_ptr<Processor> ProcessorRegistry::_create(const Type::Factory&        factory,
                                                      const QVariantMap&          configuration,
                                                      const Processor::Limits&    limits,
                                                      std::shared_ptr<const void> lease,
                                                      std::shared_ptr<Lifetime>   lifetime,
                                                      int                         inputCount,
                                                      int                         outputCount,
                                                      QStringList                 inputNames,
                                                      QStringList                 outputNames,
                                                      QString*                    error)
{
    qCDebug(registryLogTrace) << "Processor instantiation requested";
    {
        const std::lock_guard lock(lifetime->admission);
        if (!lifetime->accepting)
        {
            fail(error, "Processor registry is shutting down");
            return {};
        }
        ++lifetime->instances;
    }
    bool       transferred = false;
    const auto reservation = qScopeGuard([&] {
        if (!transferred)
        {
            --lifetime->instances;
        }
    });
    struct Hold
    {
        std::shared_ptr<const void> lease;
        Type::Factory               factory;
    };
    auto                       hold = std::make_shared<Hold>(Hold {std::move(lease), factory});
    std::unique_ptr<Processor> instance;
    try
    {
        auto runtimeLimits        = limits;
        runtimeLimits.executionId = executionContext.id;
        runtimeLimits.directory   = executionContext.directory;
        instance                  = hold->factory(configuration, runtimeLimits, error);
    }
    catch (const std::exception& exception)
    {
        fail(error, "Processor creation failed: " + QString::fromUtf8(exception.what()));
        return {};
    }
    catch (...)
    {
        fail(error, "Processor creation failed with an unknown exception");
        return {};
    }
    if (error)
    {
        *error = owned(*error);
    }
    if (!instance)
    {
        if (!error || error->isEmpty())
        {
            fail(error, "Processor factory returned no instance");
        }
        return {};
    }
    if (instance->parent() || instance->thread() != QThread::currentThread())
    {
        fail(error, "Processor factory must return an unparented instance on the calling thread");
        return {};
    }
    {
        const std::lock_guard lock(lifetime->admission);
        ++lifetime->threadInstances[QThread::currentThread()];
    }
    auto leased = std::shared_ptr<Processor>(instance.release(), [hold, lifetime](Processor* processor) mutable {
        // Keep executable code pinned even if a broken provider discards its acknowledgement.
        auto pin     = new std::shared_ptr<Hold>(std::move(hold));
        auto release = [pin, processor, lifetime] {
            auto acknowledged = std::make_shared<std::atomic<bool>>(false);
            try
            {
                processor->cancel([pin, processor, acknowledged, lifetime] {
                    if (acknowledged->exchange(true))
                    {
                        return;
                    }
                    QTimer::singleShot(0, processor, [pin, processor, lifetime] {
                        delete processor;
                        delete pin;
                        const std::lock_guard lock(lifetime->admission);
                        auto                  it = lifetime->threadInstances.find(QThread::currentThread());
                        if (it != lifetime->threadInstances.end() && --it.value() == 0)
                        {
                            lifetime->threadInstances.erase(it);
                        }
                        --lifetime->instances;
                    });
                });
            }
            catch (...)
            {
                qCCritical(registryLog) << "Processor cancellation threw; instance remains pinned";
            }
        };
        if (processor->thread() == QThread::currentThread())
        {
            release();
        }
        else
        {
            QMetaObject::invokeMethod(processor, std::move(release), Qt::QueuedConnection);
        }
    });
    transferred = true;
    if (leased->inputCount() != inputCount || leased->outputCount() != outputCount)
    {
        fail(error, "Processor factory port counts do not match catalog metadata");
        return {};
    }
    return std::make_shared<ForwardProcessor>(std::move(leased), limits, std::move(inputNames), std::move(outputNames));
}

std::shared_ptr<const ProcessorRegistry::Prepared> ProcessorRegistry::prepare(const QString&           id,
                                                                              const QVariantMap&       configuration,
                                                                              const Processor::Limits& limits,
                                                                              QString*                 error)
{
    qCDebug(registryLogTrace) << "Preparation requested" << id;
    if (error)
    {
        error->clear();
    }
    if (!_lifetime->accepting)
    {
        fail(error, "Processor registry is shutting down");
        return {};
    }
    if (limits.maxBytes <= 0 || limits.maxChunks <= 0 || limits.maxDepth <= 0 || limits.maxInstances <= 0
        || limits.eventBudget <= 0 || limits.maxSteps <= 0)
    {
        fail(error, "Processor limits must be positive");
        return {};
    }
    QSet<QString> visiting;
    int           instances = 0;
    try
    {
        return _prepare(id, configuration, limits, visiting, 1, instances, error);
    }
    catch (const std::exception& exception)
    {
        fail(error, "Processor preparation failed: " + QString::fromUtf8(exception.what()));
        return {};
    }
    catch (...)
    {
        fail(error, "Processor preparation failed with an unknown exception");
        return {};
    }
}

std::shared_ptr<const ProcessorRegistry::Prepared> ProcessorRegistry::_prepare(const QString&           id,
                                                                               const QVariantMap&       configuration,
                                                                               const Processor::Limits& limits,
                                                                               QSet<QString>&           visiting,
                                                                               int                      depth,
                                                                               int&                     instances,
                                                                               QString*                 error)
{
    if (depth > limits.maxDepth || ++instances > limits.maxInstances)
    {
        fail(error, "Processor expansion limits exceeded");
        return {};
    }
    if (visiting.contains(id))
    {
        fail(error, "Processor reference cycle: " + id);
        return {};
    }
    const auto entry = _entries.value(id);
    if (!entry)
    {
        fail(error, "Unavailable processor: " + id);
        return {};
    }
    const auto effective = resolveConfiguration(id, configuration, {}, error);
    if (!effective)
    {
        return {};
    }
    ++entry->instances;
    auto lease               = std::make_shared<Lease>();
    lease->release           = releaseCatalogLease(_lifetime->owner, entry);
    auto result              = std::make_shared<Prepared>();
    result->_retainExecution = [lifetime = _lifetime](QString* error) -> std::shared_ptr<const void> {
        const std::lock_guard lock(lifetime->admission);
        if (!lifetime->accepting)
        {
            fail(error, "Processor registry is shutting down");
            return {};
        }
        struct Execution
        {
            std::shared_ptr<Lifetime> lifetime;
            bool                      reserved = false;
            ~Execution()
            {
                if (reserved)
                {
                    --lifetime->executions;
                }
            }
        };
        auto execution      = std::make_shared<Execution>();
        execution->lifetime = lifetime;
        ++lifetime->executions;
        execution->reserved = true;
        return execution;
    };
    result->_validate = [schema = entry->schema,
                         base   = merged(entry->defaults, *effective)](const QVariantMap& overrides, QString* error) {
        const auto errors = schema->validate(schema->activeValues(merged(base, overrides)));
        return errors.isEmpty() || fail(error, "Invalid processor configuration: " + errors.first().message);
    };
    result->_configuration                  = *effective;
    result->_limits                         = limits;
    result->_activeInstancesOnCurrentThread = [lifetime = _lifetime] {
        const std::lock_guard lock(lifetime->admission);
        return lifetime->threadInstances.value(QThread::currentThread());
    };
    result->_inputCount  = entry->type.inputCount;
    result->_outputCount = entry->type.outputCount;
    result->_inputNames  = entry->type.inputNames;
    result->_outputNames = entry->type.outputNames;
    visiting.insert(id);
    const auto leave = qScopeGuard([&] { visiting.remove(id); });
    if (entry->saved && (entry->type.kind == "lineflow" || entry->type.kind == "tap"))
    {
        struct Child
        {
            QString                         name;
            std::shared_ptr<const Prepared> prepared;
            int                             lane    = 0;
            bool                            flipped = false;
        };
        std::vector<Child> children;
        for (const auto& value : entry->type.definition.value("nodes").toList())
        {
            const auto node   = value.toMap();
            const auto target = node.value(node.contains("type") ? "type" : "reference").toString();
            auto       child  = _prepare(target,
                                         node.value("configuration").toMap(),
                                         limits,
                                         visiting,
                                         depth + 1,
                                         instances,
                                         error);
            if (!child)
            {
                return {};
            }
            const auto childType = _entries.value(target);
            if (!childType || !validLineflowNode(entry->type, node, childType->type, error))
            {
                return {};
            }
            const auto name = node.value("name").toString();
            if (child->_composite)
            {
                for (const auto& path : child->_paths)
                {
                    result->_paths.append(name + '/' + path);
                }
            }
            else
            {
                result->_paths.append(name);
            }
            const auto laneName = node.value("lane", "rx").toString();
            children.push_back({name,
                                std::move(child),
                                laneName == "duplex" ? 2 :
                                laneName == "tx"     ? 1 :
                                                       0,
                                node.value("flipped", false).toBool()});
        }
        // A Tap additionally owns the independently executing copy Lineflow.
        instances += 2;
        if (instances > limits.maxInstances)
        {
            fail(error, "Processor expansion limits exceeded by Lineflow endpoints");
            return {};
        }
        for (const auto& endpoint : {"initial", "final"})
        {
            if (entry->type.kind == "tap" && QString::fromLatin1(endpoint) == "initial")
            {
                continue;
            }
            const auto name                  = '@' + QString::fromLatin1(endpoint);
            const auto endpointConfiguration = LineflowEndpoint::
                resolveConfiguration(entry->type.definition.value(endpoint).toMap(),
                                     effective->value("overrides").toMap().value(name).toMap(),
                                     entry->type.inputCount,
                                     error);
            if (!endpointConfiguration)
            {
                return {};
            }
            if (endpointConfiguration->value("enabled").toBool()
                && endpointConfiguration->value("recordingMode").toString() == "lines")
            {
                fail(error, "Rendered line recording requires the terminal root final endpoint");
                return {};
            }
        }
        if (entry->type.kind != "tap")
        {
            result->_paths.prepend(QStringLiteral("@initial"));
        }
        result->_paths.append(QStringLiteral("@final"));
        result->_composite   = true;
        const auto paths     = result->_paths;
        const auto defaults  = effective->value("overrides").toMap();
        const auto snapshot  = result->_configuration;
        result->_instantiate = ownerFactory(
            _lifetime->owner,
            [lifetime = _lifetime,
             lease,
             entry,
             children = std::move(children),
             paths,
             defaults,
             snapshot,
             limits](const QVariantMap& overrides, QString* error) -> std::shared_ptr<Processor> {
                auto values = merged(defaults, overrides);
                for (auto it = values.cbegin(); it != values.cend(); ++it)
                {
                    if (!paths.contains(it.key()) || it.value().typeId() != QMetaType::QVariantMap)
                    {
                        fail(error, "Unknown processor occurrence or invalid override map: " + it.key());
                        return {};
                    }
                }
                auto finalConfiguration = snapshot;
                finalConfiguration.insert("overrides", values);
                const auto errors = entry->schema->validate(finalConfiguration);
                if (!errors.isEmpty())
                {
                    fail(error, "Invalid composite processor configuration: " + errors.first().message);
                    return {};
                }
                std::vector<std::shared_ptr<Processor>> nodes;
                for (const auto& child : children)
                {
                    QVariantMap childOverrides;
                    if (child.prepared->_composite)
                    {
                        for (auto it = values.cbegin(); it != values.cend(); ++it)
                        {
                            if (it.key().startsWith(child.name + '/'))
                            {
                                childOverrides.insert(it.key().mid(child.name.size() + 1), it.value());
                            }
                        }
                    }
                    else
                    {
                        childOverrides = values.value(child.name).toMap();
                    }
                    auto instance = child.prepared->instantiate(childOverrides, error);
                    if (!instance)
                    {
                        return {};
                    }
                    nodes.push_back(std::move(instance));
                }
                auto configuration = snapshot;
                configuration.insert("overrides", values);
                for (const auto& endpoint : {"initial", "final"})
                {
                    if (entry->type.kind == "tap" && QString::fromLatin1(endpoint) == "initial")
                    {
                        continue;
                    }
                    const auto name     = '@' + QString::fromLatin1(endpoint);
                    const auto resolved = LineflowEndpoint::resolveConfiguration(entry->type.definition.value(endpoint)
                                                                                     .toMap(),
                                                                                 values.value(name).toMap(),
                                                                                 entry->type.inputCount,
                                                                                 error);
                    if (!resolved)
                    {
                        return {};
                    }
                    auto processor = LineflowEndpoint::create(*resolved, entry->type.inputCount, limits, error);
                    if (!processor)
                    {
                        return {};
                    }
                    if (name == "@initial")
                    {
                        nodes.insert(nodes.begin(), std::move(processor));
                    }
                    else
                    {
                        nodes.push_back(std::move(processor));
                    }
                }
                QStringList       nodeNames;
                std::vector<int>  lanes;
                std::vector<bool> flipped;
                for (const auto& child : children)
                {
                    nodeNames.append(child.name);
                    lanes.push_back(child.lane);
                    flipped.push_back(child.flipped);
                }
                if (entry->type.kind != "tap")
                {
                    nodeNames.prepend(QStringLiteral("@initial"));
                }
                nodeNames.append(QStringLiteral("@final"));
                const int endpointLane = entry->type.inputCount == 2 ? 2 : 0;
                if (entry->type.kind != "tap")
                {
                    lanes.insert(lanes.begin(), endpointLane);
                }
                lanes.push_back(endpointLane);
                if (entry->type.kind != "tap")
                {
                    flipped.insert(flipped.begin(), false);
                }
                flipped.push_back(false);
                Type::Factory factory = [nodes       = std::move(nodes),
                                         nodeNames   = std::move(nodeNames),
                                         lanes       = std::move(lanes),
                                         flipped     = std::move(flipped),
                                         inputNames  = entry->type.inputNames,
                                         outputNames = entry->type.outputNames,
                                         channels    = entry->type.inputCount,
                                         tap         = entry->type.kind
                                                    == "tap"](const QVariantMap&       config,
                                                      const Processor::Limits& limits,
                                                      QString* error) mutable -> std::unique_ptr<Processor> {
                    auto branch = Lineflow::compose(std::move(nodes),
                                                    config,
                                                    limits,
                                                    std::move(nodeNames),
                                                    channels,
                                                    std::move(lanes),
                                                    std::move(flipped),
                                                    inputNames,
                                                    outputNames);
                    if (tap)
                    {
                        return Tap::compose(std::move(branch), config, limits, error);
                    }
                    return branch;
                };
                return _create(factory,
                               configuration,
                               limits,
                               lease,
                               lifetime,
                               entry->type.inputCount,
                               entry->type.outputCount,
                               entry->type.inputNames,
                               entry->type.outputNames,
                               error);
            });
        return result;
    }
    Type::Factory                                  factory = entry->type.create;
    std::vector<std::shared_ptr<const Prepared>>   referencePins;
    std::shared_ptr<ProviderEntry>                 provider;
    std::shared_ptr<Lease>                         providerLease;
    const auto                                     declarations = declaredChildren(entry->type);
    QMap<QString, std::shared_ptr<const Prepared>> declaredPrepared;
    Provider::References                           declaredFactories;
    for (auto it = declarations.cbegin(); it != declarations.cend(); ++it)
    {
        const auto declaration = it.value().toMap();
        auto       child       = _prepare(declaration.value("id").toString(),
                                          merged(declaration.value("configuration").toMap(),
                                                 effective->value("children").toMap().value(it.key()).toMap()),
                                          limits,
                                          visiting,
                                          depth + 1,
                                          instances,
                                          error);
        if (!child)
        {
            return {};
        }
        referencePins.push_back(child);
        declaredPrepared.insert(it.key(), child);
        declaredFactories.insert(it.key(),
                                 [child](const QVariantMap& overrides,
                                         const Processor::Limits&,
                                         QString* error) -> std::unique_ptr<Processor> {
                                     auto instance = child->instantiate(overrides, error);
                                     return instance ? std::make_unique<ForwardProcessor>(std::move(instance)) :
                                                       nullptr;
                                 });
    }
    result->_validate = [schema = entry->schema,
                         base   = merged(entry->defaults, *effective),
                         declarations,
                         declaredPrepared](const QVariantMap& overrides, QString* error) {
        auto        values = merged(base, overrides);
        QVariantMap children;
        if (!declarations.isEmpty())
        {
            if (values.contains("children") && values.value("children").typeId() != QMetaType::QVariantMap)
            {
                return fail(error, "Child overrides must be a mapping");
            }
            children = values.take("children").toMap();
            for (auto it = children.cbegin(); it != children.cend(); ++it)
            {
                if (!declarations.contains(it.key()) || it.value().typeId() != QMetaType::QVariantMap)
                {
                    return fail(error, "Unknown child alias or invalid override: " + it.key());
                }
            }
            for (auto it = declaredPrepared.cbegin(); it != declaredPrepared.cend(); ++it)
            {
                if (!it.value()->_validate(children.value(it.key()).toMap(), error))
                {
                    return false;
                }
            }
        }
        const auto errors = schema->validate(schema->activeValues(values));
        return errors.isEmpty() || fail(error, "Invalid processor configuration: " + errors.first().message);
    };
    if (entry->saved)
    {
        provider = _providers.value(entry->type.kind);
        if (!provider)
        {
            fail(error, "Unavailable processor provider: " + entry->type.kind);
            return {};
        }
        ++provider->instances;
        providerLease                   = std::make_shared<Lease>();
        providerLease->release          = releaseCatalogLease(_lifetime->owner, provider);
        Provider::References references = declaredFactories;
        for (const auto& reference : declarations.isEmpty() ? entry->type.references : QStringList {})
        {
            auto child = _prepare(reference, {}, limits, visiting, depth + 1, instances, error);
            if (!child)
            {
                return {};
            }
            references.insert(reference,
                              [child](const QVariantMap& overrides,
                                      const Processor::Limits&,
                                      QString* error) -> std::unique_ptr<Processor> {
                                  auto instance = child->instantiate(overrides, error);
                                  return instance ? std::make_unique<ForwardProcessor>(std::move(instance)) : nullptr;
                              });
        }
        if (provider->provider.validate)
        {
            const bool valid = provider->provider.validate(entry->type.definition, error);
            if (error)
            {
                *error = owned(*error);
            }
            if (!valid)
            {
                return {};
            }
        }
        factory = provider->provider.prepare(entry->type.definition, *effective, references, limits, error);
        if (error)
        {
            *error = owned(*error);
        }
        if (!factory)
        {
            if (!error || error->isEmpty())
            {
                fail(error, "Processor provider returned no prepared factory");
            }
            return {};
        }
        // Retain every referenced preparation through the returned factory lifetime.
        auto preparedFactory = std::move(factory);
        factory = [references, preparedFactory = std::move(preparedFactory)](const QVariantMap&       config,
                                                                             const Processor::Limits& limits,
                                                                             QString*                 error) {
            return preparedFactory(config, limits, error);
        };
    }
    else
    {
        // Native declarations may also depend on catalog entries for cycle and availability checks.
        for (const auto& reference : declarations.isEmpty() ? entry->type.references : QStringList {})
        {
            auto child = _prepare(reference, {}, limits, visiting, depth + 1, instances, error);
            if (!child)
            {
                return {};
            }
            referencePins.push_back(std::move(child));
        }
    }
    result->_instantiate = ownerFactory(_lifetime->owner,
                                        [lifetime = _lifetime,
                                         lease,
                                         providerLease,
                                         entry,
                                         referencePins,
                                         declaredFactories,
                                         validate = result->_validate,
                                         declarations,
                                         factory   = std::move(factory),
                                         effective = *effective,
                                         limits](const QVariantMap& overrides,
                                                 QString*           error) -> std::shared_ptr<Processor> {
                                            if (!declarations.isEmpty() && !validate(overrides, error))
                                            {
                                                return {};
                                            }
                                            auto configuration = merged(merged(entry->defaults, effective), overrides);
                                            QVariantMap childOverrides;
                                            if (!declarations.isEmpty())
                                            {
                                                if (configuration.contains("children")
                                                    && configuration.value("children").typeId()
                                                           != QMetaType::QVariantMap)
                                                {
                                                    fail(error, "Child overrides must be a mapping");
                                                    return {};
                                                }
                                                childOverrides = configuration.take("children").toMap();
                                                for (auto it = childOverrides.cbegin(); it != childOverrides.cend();
                                                     ++it)
                                                {
                                                    if (!declarations.contains(it.key())
                                                        || it.value().typeId() != QMetaType::QVariantMap)
                                                    {
                                                        fail(error,
                                                             "Unknown child alias or invalid override: " + it.key());
                                                        return {};
                                                    }
                                                }
                                            }
                                            configuration     = entry->schema->activeValues(configuration);
                                            const auto errors = entry->schema->validate(configuration);
                                            if (!errors.isEmpty())
                                            {
                                                fail(error,
                                                     "Invalid processor configuration at " + errors.first().path + ": "
                                                         + errors.first().message);
                                                return {};
                                            }
                                            auto instanceFactory = factory;
                                            if (entry->type.bindChildren)
                                            {
                                                Provider::References children;
                                                for (auto it = declaredFactories.cbegin();
                                                     it != declaredFactories.cend();
                                                     ++it)
                                                {
                                                    const auto base = childOverrides.value(it.key()).toMap();
                                                    children.insert(it.key(),
                                                                    [create = it.value(),
                                                                     base](const QVariantMap&       values,
                                                                           const Processor::Limits& limits,
                                                                           QString*                 error) {
                                                                        return create(merged(base, values),
                                                                                      limits,
                                                                                      error);
                                                                    });
                                                }
                                                instanceFactory = entry->type.bindChildren(children);
                                                if (!instanceFactory)
                                                {
                                                    fail(error, "Child binding returned no factory");
                                                    return {};
                                                }
                                            }
                                            if (!declarations.isEmpty())
                                            {
                                                configuration.insert("children", childOverrides);
                                            }
                                            struct Pins
                                            {
                                                std::shared_ptr<Lease>                       entry;
                                                std::shared_ptr<Lease>                       provider;
                                                std::vector<std::shared_ptr<const Prepared>> references;
                                            };
                                            auto pins = std::make_shared<Pins>(
                                                Pins {lease, providerLease, referencePins});
                                            return _create(instanceFactory,
                                                           configuration,
                                                           limits,
                                                           pins,
                                                           lifetime,
                                                           entry->type.inputCount,
                                                           entry->type.outputCount,
                                                           entry->type.inputNames,
                                                           entry->type.outputNames,
                                                           error);
                                        });
    return result;
}

std::shared_ptr<Processor> ProcessorRegistry::create(const QString&           id,
                                                     const QVariantMap&       configuration,
                                                     const Processor::Limits& limits,
                                                     QString*                 error)
{
    auto prepared = prepare(id, configuration, limits, error);
    return prepared ? prepared->instantiate({}, error) : nullptr;
}
