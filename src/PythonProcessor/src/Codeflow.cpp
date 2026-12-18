#include "Codeflow.h"

#include "Embedded/EmbeddedService.h"
#include "Gui/PythonHighlighter.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPointer>
#include <QProcess>
#include <QQueue>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <QtEndian>
#include <Termaster/Lineflow.h>
#include <algorithm>
#include <functional>
#include <map>
#include <vector>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace
{
Q_LOGGING_CATEGORY(pythonLog, "termaster.processing.python")
Q_LOGGING_CATEGORY(pythonTrace, "termaster.processing.python.trace", QtInfoMsg)
constexpr qsizetype maxHeader = 4 * 1024 * 1024;
constexpr qsizetype maxSource = 2 * 1024 * 1024;

bool fail(QString* error, const QString& text)
{
    if (error)
    {
        *error = text;
    }
    return false;
}

bool executionMode(const QVariantMap& source, QString* error)
{
    const auto mode = source.value("executionMode", "process");
    if (mode.typeId() != QMetaType::QString || (mode != "process" && mode != "embedded"))
    {
        return fail(error, "Python source.executionMode must be process or embedded");
    }
    return mode != "embedded" || EmbeddedService::compatible(source, error);
}

int timeout(const QVariantMap& source, const QString& key, int fallback)
{
    return std::clamp(source.value(key, fallback).toInt(), 20, 30000);
}

QVariantMap sourceForExecution(QVariantMap source, const QString& directory, QString* error)
{
    auto file = source.value("file").toString();
    if (!file.isEmpty())
    {
        if (QDir::isRelativePath(file))
        {
            if (directory.isEmpty())
            {
                fail(error, "A relative script path requires an open workspace");
                return {};
            }
            file = QDir(directory).absoluteFilePath(file);
        }
        const auto expected = source.value("digest").toString();
        if (!source.contains("code") || !expected.isEmpty())
        {
            QFile input(file);
            if (!input.open(QIODevice::ReadOnly) || input.size() > maxSource)
            {
                fail(error, "Cannot read Python source (limit 2 MiB): " + file + ": " + input.errorString());
                return {};
            }
            const auto bytes = input.readAll();
            if (!expected.isEmpty()
                && expected != QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()))
            {
                fail(error, "Python source changed; Check and Apply the new revision: " + file);
                return {};
            }
            source.insert("code", QString::fromUtf8(bytes));
        }
        source.insert("file", QDir::cleanPath(file));
    }
    if (source.value("code").toString().toUtf8().size() > maxSource || source.value("code").toString().isEmpty())
    {
        fail(error, "Python source must contain 1 byte to 2 MiB of UTF-8 text");
        return {};
    }
    return source;
}

class Host final : public QObject, public std::enable_shared_from_this<Host>
{
public:
    using Handler = std::function<void(const QVariantMap&, const QByteArray&)>;
    QProcess               process;
    QMap<QString, Handler> handlers;
    QString                failure;
    QString                python;
    qsizetype              payloadLimit;

    Host(QString executable, qsizetype maxBytes) : python(std::move(executable)), payloadLimit(maxBytes)
    {
        clock.start();
        connect(&process, &QProcess::readyReadStandardOutput, this, [this] { read(); });
        connect(&process, &QProcess::readyReadStandardError, this, [this] {
            const auto bytes = process.readAllStandardError();
            if (diagnosticBytes < 65536)
            {
                const auto bounded  = bytes.left(65536 - diagnosticBytes);
                diagnosticBytes    += bounded.size();
                diagnostics        += QString::fromUtf8(bounded);
                qCInfo(pythonLog).noquote() << QString::fromUtf8(bounded).trimmed();
            }
        });
        connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
            if (!closing && failure.isEmpty())
            {
                fault(QString("Python execution process exited (%1)").arg(code));
            }
        });
        timer.setInterval(10);
        connect(&timer, &QTimer::timeout, this, [this] {
            for (auto it = deadlines.cbegin(); it != deadlines.cend(); ++it)
            {
                if (it.value() <= clock.elapsed())
                {
                    fault("Python execution deadline exceeded; the diagram process was stopped");
                    return;
                }
            }
        });
    }
    ~Host() override
    {
        closing = true;
        timer.stop();
        process.kill();
        process.waitForFinished(500);
#ifdef Q_OS_WIN
        if (job)
        {
            CloseHandle(job);
        }
#endif
    }
    bool start(QString* error)
    {
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("PYTHONDONTWRITEBYTECODE", "1");
        process.setProcessEnvironment(env);
        process.setProgram(python);
        process.setArguments({"-u", "-I", "-B", Codeflow::hostScript()});
        process.start();
        if (!process.waitForStarted(2000))
        {
            return fail(error, "Cannot start Python: " + process.errorString());
        }
#ifdef Q_OS_WIN
        job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info {};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        const auto child    = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(process.processId()));
        const bool assigned = job && child
                           && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info))
                           && AssignProcessToJobObject(job, child);
        if (child)
        {
            CloseHandle(child);
        }
        if (!assigned)
        {
            fault("Cannot establish Python process-tree ownership");
            return fail(error, failure);
        }
#endif
        timer.start();
        qCInfo(pythonLog) << "Python diagram process started" << process.processId();
        return true;
    }
    quint64 next()
    {
        return ++sequence;
    }
    bool send(QVariantMap header, const QByteArray& bytes = {})
    {
        if (!failure.isEmpty() || process.state() == QProcess::NotRunning)
        {
            return false;
        }
        header.insert("protocol", 2);
        header.insert("bytes", bytes.size());
        const auto json = QJsonDocument::fromVariant(header).toJson(QJsonDocument::Compact);
        if (json.size() > maxHeader || bytes.size() > payloadLimit)
        {
            fault("Python protocol message exceeds limits");
            return false;
        }
        QByteArray frame(4, Qt::Uninitialized);
        qToBigEndian<quint32>(quint32(json.size()), frame.data());
        frame                      += json;
        frame                      += bytes;
        const qsizetype queueLimit  = std::max<qsizetype>(8 * 1024 * 1024, 4 * payloadLimit + maxHeader);
        if (process.bytesToWrite() + frame.size() > queueLimit)
        {
            fault("Python protocol output queue is full");
            return false;
        }
        if (process.write(frame) != frame.size())
        {
            fault("Cannot queue Python request");
            return false;
        }
        return true;
    }
    QVariantMap blocking(QVariantMap                              header,
                         int                                      milliseconds,
                         QString*                                 error,
                         const std::shared_ptr<std::atomic_bool>& cancelled = {},
                         const QByteArray&                        data      = {})
    {
        const auto request = next();
        header.insert("request", qlonglong(request));
        blockingRequests.insert(request);
        const auto scope = qScopeGuard([&] { blockingRequests.remove(request); });
        if (!send(header, data))
        {
            fail(error, failure);
            return {};
        }
        QElapsedTimer elapsed;
        elapsed.start();
        while (!replies.contains(request) && failure.isEmpty())
        {
            if ((cancelled && *cancelled) || elapsed.elapsed() >= milliseconds)
            {
                fault(cancelled && *cancelled ? "Python operation cancelled" : "Python startup/inspection timed out");
                break;
            }
            process.waitForReadyRead(20);
            read();
            if (process.state() == QProcess::NotRunning && failure.isEmpty())
            {
                fault("Python process exited: " + diagnostics.right(4096));
            }
        }
        if (!failure.isEmpty())
        {
            fail(error, failure);
            return {};
        }
        auto reply = replies.take(request);
        if (reply.value("op").toString() == "error")
        {
            fail(error, reply.value("error").toString());
            return {};
        }
        return reply;
    }
    void deadline(quint64 request, int ms)
    {
        deadlines.insert(request, clock.elapsed() + ms);
    }
    void finished(quint64 request)
    {
        deadlines.remove(request);
    }
    void fault(QString error)
    {
        const auto retained = shared_from_this();
        if (!failure.isEmpty())
        {
            return;
        }
        failure = std::move(error);
        timer.stop();
        closing = true;
        process.kill();
#ifdef Q_OS_WIN
        if (job)
        {
            CloseHandle(job);
            job = nullptr;
        }
#endif
        qCWarning(pythonLog).noquote() << failure;
        const auto callbacks = handlers;
        for (const auto& callback : callbacks)
        {
            callback(
                {
                    {   "op", "fault"},
                    {"error", failure}
            },
                {});
        }
    }
    QString diagnostics;

private:
    QByteArray                 buffer;
    QMap<quint64, QVariantMap> replies;
    QSet<quint64>              blockingRequests;
    QMap<quint64, qint64>      deadlines;
    QElapsedTimer              clock;
    QTimer                     timer;
    quint64                    sequence        = 0;
    qsizetype                  diagnosticBytes = 0;
    bool                       closing         = false;
#ifdef Q_OS_WIN
    HANDLE job = nullptr;
#endif
    void read()
    {
        const auto retained  = shared_from_this();
        buffer              += process.readAllStandardOutput();
        if (buffer.size() > maxHeader + std::max<qsizetype>(payloadLimit * 4, 8 * 1024 * 1024))
        {
            fault("Python input channel exceeded its limit");
            return;
        }
        while (buffer.size() >= 4 && failure.isEmpty())
        {
            const auto size = qFromBigEndian<quint32>(buffer.constData());
            if (size < 2 || size > maxHeader)
            {
                fault("Invalid Python protocol header size");
                return;
            }
            if (buffer.size() < 4 + size)
            {
                return;
            }
            QJsonParseError parse;
            const auto      doc     = QJsonDocument::fromJson(buffer.mid(4, size), &parse);
            const auto      header  = doc.toVariant().toMap();
            const qint64    payload = header.value("bytes", 0).toLongLong();
            if (parse.error != QJsonParseError::NoError || !doc.isObject() || header.value("protocol").toInt() != 2
                || payload < 0 || payload > payloadLimit)
            {
                fault("Invalid Python protocol frame");
                return;
            }
            if (buffer.size() < 4 + size + payload)
            {
                return;
            }
            const auto bytes = buffer.mid(4 + size, payload);
            buffer.remove(0, 4 + size + payload);
            const auto op      = header.value("op").toString();
            const auto request = header.value("request").toULongLong();
            const auto node    = header.value("node").toString();
            if (op == "log")
            {
                if (diagnosticBytes < 65536)
                {
                    const auto text   = header.value("message").toString().left(4096);
                    diagnosticBytes  += text.toUtf8().size() + 1;
                    diagnostics      += text + "\n";
                    const auto level  = header.value("level").toString();
                    if (level == "debug" || level == "trace")
                    {
                        qCDebug(pythonTrace).noquote() << text;
                    }
                    else if (level == "warning" || level == "warn")
                    {
                        qCWarning(pythonLog).noquote() << text;
                    }
                    else if (level == "error" || level == "critical")
                    {
                        qCCritical(pythonLog).noquote() << text;
                    }
                    else
                    {
                        qCInfo(pythonLog).noquote() << text;
                    }
                }
            }
            else if (blockingRequests.contains(request) && (op == "ready" || op == "described" || op == "error"))
            {
                replies.insert(request, header);
            }
            else if (!node.isEmpty() && handlers.contains(node))
            {
                handlers.value(node)(header, QByteArray(bytes.constData(), bytes.size()));
            }
            else if (op == "described" || op == "ready" || op == "error")
            {
                replies.insert(request, header);
            }
            // Responses from a retired instance cannot affect its replacement.
        }
    }
};

thread_local QMap<QString, std::weak_ptr<Host>> graphHosts;

class ScriptProcessor final : public Processor
{
public:
    struct Pending
    {
        Callbacks callbacks;
        int       port   = 0;
        qsizetype bytes  = 0;
        qsizetype chunks = 0;
    };
    struct ChildCall
    {
        QString alias;
        quint64 request = 0;
        Chunk   input;
    };
    ScriptProcessor(std::shared_ptr<Host>                  host,
                    QVariantMap                            source,
                    QVariantMap                            configuration,
                    ProcessorCatalog::Provider::References references,
                    Limits                                 limits,
                    QString                                directory,
                    QVariantMap                            reportedConfiguration = {}) :
        _host(std::move(host)), _source(std::move(source)), _configuration(std::move(configuration)), _limits(limits),
        _directory(std::move(directory)), _id(QUuid::createUuid().toString(QUuid::WithoutBraces)),
        _reportedConfiguration(std::move(reportedConfiguration))
    {
        _retryTimer.setInterval(1);
        connect(&_retryTimer, &QTimer::timeout, this, [this] { _retryCalls(); });
        _description = _source.value("description").toMap();
        _inputs      = _description.value("inputs").toList();
        _outputs     = _description.value("outputs").toList();
        _references  = std::move(references);
        QPointer<ScriptProcessor> guard(this);
        _host->handlers.insert(_id, [guard](const auto& header, const auto& bytes) {
            if (guard)
            {
                guard->_receive(header, bytes);
            }
        });
    }
    ~ScriptProcessor() override
    {
        _host->handlers.remove(_id);
        if (!_quiescent)
        {
            // A partial factory failure must retain child/provider ownership until
            // asynchronous cancellation acknowledges actual quiescence.
            for (const auto& child : std::as_const(_children))
            {
                child->cancel([retained = child] { });
            }
        }
    }
    bool start(QString* error)
    {
        auto source = sourceForExecution(_source, _directory, error);
        if (source.isEmpty())
        {
            return false;
        }
        const auto aliases   = _description.value("nodes").toMap();
        const auto overrides = _configuration.value("children").toMap();
        if (_configuration.contains("children") && _configuration.value("children").typeId() != QMetaType::QVariantMap)
        {
            return fail(error, "Python children configuration must be a map");
        }
        for (auto it = overrides.cbegin(); it != overrides.cend(); ++it)
        {
            if (!aliases.contains(it.key()) || it.value().typeId() != QMetaType::QVariantMap)
            {
                return fail(error, "Unknown or invalid Python child override: " + it.key());
            }
        }
        auto parameters = _configuration;
        parameters.remove("children");
        for (auto it = aliases.cbegin(); it != aliases.cend(); ++it)
        {
            const auto reference = it.key();
            if (!_references.contains(reference))
            {
                return fail(error, "Unknown declared child processor: " + reference);
            }
            auto child = _references.value(reference)(overrides.value(reference).toMap(), _limits, error);
            if (!child)
            {
                return false;
            }
            auto instance = std::shared_ptr<Processor>(std::move(child));
            _children.insert(it.key(), instance);
            QPointer<ScriptProcessor> guard(this);
            instance->setOutputHandler([guard, reference](Chunk) {
                if (guard && !guard->_stopped)
                {
                    guard->_host->fault("Unsolicited output from Python declared child: " + reference);
                }
            });
            instance->setErrorHandler([guard, reference](QString cause) {
                if (guard && !guard->_stopped)
                {
                    guard->_host->fault("Python declared child " + reference + ": " + cause);
                }
            });
            ++_activatingChildren;
            instance->activate([guard](QString cause) {
                if (!guard || guard->_stopped)
                {
                    return;
                }
                if (!cause.isEmpty())
                {
                    guard->_host->fault("Python declared child activation failed: " + cause);
                    return;
                }
                --guard->_activatingChildren;
                guard->_ready = guard->_pythonReady && guard->_activatingChildren == 0;
            });
        }
        if (!_host->failure.isEmpty())
        {
            return fail(error, _host->failure);
        }
        _startRequest = _host->next();
        _host->deadline(_startRequest, timeout(_source, "startupTimeoutMs", 3500));
        if (!_host->send({
                {          "op",                                                                       "create"},
                {"inlineResult",                                                                           true},
                {     "request",                                                       qlonglong(_startRequest)},
                {        "node",                                                                            _id},
                {      "source",                                                                         source},
                {  "parameters",                                                                     parameters},
                {    "expected",                                                                   _description},
                {   "directory",                                                                     _directory},
                {      "limits", QVariantMap {{"maxBytes", _limits.maxBytes}, {"maxChunks", _limits.maxChunks}}}
        }))
        {
            return fail(error, _host->failure);
        }
        return true;
    }
    QString diagnostics() const override
    {
        return _host->diagnostics;
    }
    QVariantMap configuration() const override
    {
        return _reportedConfiguration.isEmpty() ? _configuration : _reportedConfiguration;
    }
    int inputCount() const override
    {
        return _inputs.size();
    }
    int outputCount() const override
    {
        return _outputs.size();
    }
    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        if (_stopped || !_host->failure.isEmpty() || input.port < 0 || input.port >= inputCount()
            || input.bytes.size() > _limits.maxBytes)
        {
            return AcceptResult::Rejected;
        }
        if (!_ready)
        {
            return AcceptResult::WouldBlock;
        }
        for (const auto& pending : _pending)
        {
            if (pending.port == input.port)
            {
                return AcceptResult::WouldBlock;
            }
        }
        const auto request = _host->next();
        _pending.insert(request, {std::move(callbacks), input.port, 0, 0});
        _host->deadline(request, timeout(_source, "timeoutMs", 1000));
        _host->send(
            {
                {     "op",           "packet"},
                {   "node",                _id},
                {"request", qlonglong(request)},
                {   "port",         input.port}
        },
            input.bytes);
        return AcceptResult::Accepted;
    }
    void cancel(std::function<void()> ready) override
    {
        if (_quiescent)
        {
            if (ready)
            {
                ready();
            }
            return;
        }
        if (ready)
        {
            _cancelled.push_back(std::move(ready));
        }
        if (_stopped)
        {
            return;
        }
        _stopped         = true;
        _settingUpCancel = true;
        _host->finished(_startRequest);
        for (auto it = _pending.cbegin(); it != _pending.cend(); ++it)
        {
            _host->finished(it.key());
        }
        _pending.clear();
        _credits.clear();
        _creditBytes = 0;
        _retryTimer.stop();
        _queuedCalls.clear();
        _childCalls.clear();
        _queuedCallBytes = 0;
        setOutputHandler({});
        setErrorHandler({});
        _remainingChildren = _children.size();
        QPointer<ScriptProcessor> guard(this);
        for (const auto& child : std::as_const(_children))
        {
            child->cancel([guard] {
                if (guard)
                {
                    --guard->_remainingChildren;
                    guard->_finishCancel();
                }
            });
        }
        if (!_host->failure.isEmpty())
        {
            _pythonStopped = true;
        }
        else
        {
            _cancelRequest = _host->next();
            _host->deadline(_cancelRequest, timeout(_source, "stopTimeoutMs", 500));
            _host->send({
                {     "op",                  "cancel"},
                {   "node",                       _id},
                {"request", qlonglong(_cancelRequest)}
            });
        }
        _settingUpCancel = false;
        _finishCancel();
    }
    qint64 processId() const
    {
        return _host->process.processId();
    }

private:
    std::shared_ptr<Host>                     _host;
    QVariantMap                               _source;
    QVariantMap                               _configuration;
    Limits                                    _limits;
    QString                                   _directory;
    QString                                   _id;
    QVariantMap                               _reportedConfiguration;
    QVariantMap                               _description;
    QVariantList                              _inputs;
    QVariantList                              _outputs;
    ProcessorCatalog::Provider::References    _references;
    QMap<QString, std::shared_ptr<Processor>> _children;
    QMap<quint64, Pending>                    _pending;
    QQueue<ChildCall>                         _queuedCalls;
    QSet<quint64>                             _childCalls;
    QTimer                                    _retryTimer;
    qsizetype                                 _queuedCallBytes = 0;
    std::vector<std::function<void()>>        _cancelled;
    quint64                                   _cancelRequest      = 0;
    quint64                                   _startRequest       = 0;
    bool                                      _ready              = false;
    bool                                      _pythonReady        = false;
    int                                       _activatingChildren = 0;
    bool                                      _settingUpCancel    = false;
    int                                       _remainingChildren  = 0;
    bool                                      _stopped            = false;
    bool                                      _pythonStopped      = false;
    bool                                      _quiescent          = false;

    struct Credit
    {
        Chunk   output;
        quint64 request     = 0;
        bool    finalResult = false;
    };
    QMap<quint64, Credit> _credits;
    quint64               _lastSend    = 0;
    qsizetype             _creditBytes = 0;

    void _deliverCredit(quint64 send)
    {
        auto it = _credits.find(send);
        if (_stopped || it == _credits.end())
        {
            return;
        }
        // Preserve FIFO on each output port while allowing independent ports to progress.
        for (auto prior = _credits.cbegin(); prior != _credits.cend() && prior.key() != send; ++prior)
        {
            if (prior->output.port == it->output.port)
            {
                return;
            }
        }
        const auto                packet      = it->output;
        const auto                request     = it->request;
        const auto                finalResult = it->finalResult;
        QPointer<ScriptProcessor> guard(this);
        auto                      wake = [guard, send] {
            if (guard)
            {
                QMetaObject::invokeMethod(
                    guard,
                    [guard, send] {
                        if (guard)
                        {
                            guard->_deliverCredit(send);
                        }
                    },
                    Qt::QueuedConnection);
            }
        };
        Admission result;
        if (!request)
        {
            result = admitOutput(packet, wake);
        }
        else
        {
            auto pending = _pending.find(request);
            if (pending == _pending.end())
            {
                _host->fault("Stale Python output request");
                return;
            }
            const auto callbacks = pending->callbacks;
            if (callbacks.admit)
            {
                result = callbacks.admit(packet, wake);
            }
            else
            {
                if (callbacks.output)
                {
                    callbacks.output(packet);
                }
                result = Admission::Accepted;
            }
        }
        if (!guard || _stopped)
        {
            return;
        }
        if (result == Admission::WouldBlock)
        {
            return;
        }
        if (result == Admission::Closed)
        {
            _host->fault("Python output route closed");
            return;
        }
        _creditBytes -= packet.bytes.size();
        _credits.remove(send);
        _host->send({
            {     "op",      "admitted"},
            {   "node",             _id},
            {   "send", qlonglong(send)},
            {"request",               0}
        });
        if (!guard || _stopped)
        {
            return;
        }
        for (auto next = _credits.cbegin(); next != _credits.cend(); ++next)
        {
            if (next->output.port == packet.port)
            {
                const auto nextId = next.key();
                QMetaObject::invokeMethod(
                    this,
                    [guard, nextId] {
                        if (guard)
                        {
                            guard->_deliverCredit(nextId);
                        }
                    },
                    Qt::QueuedConnection);
                break;
            }
        }
        if (finalResult)
        {
            _complete(request, {});
        }
    }

    void _complete(quint64 request, const QString& error)
    {
        _host->finished(request);
        const auto pending = _pending.take(request);
        if (pending.callbacks.completed)
        {
            pending.callbacks.completed(error);
        }
    }

    void _finishCancel()
    {
        if (!_stopped || !_pythonStopped || _remainingChildren || _quiescent || _settingUpCancel)
        {
            return;
        }
        _quiescent = true;
        _children.clear();
        const auto callbacks = std::move(_cancelled);
        for (const auto& callback : callbacks)
        {
            callback();
        }
    }
    void _receive(const QVariantMap& header, const QByteArray& data)
    {
        const auto op      = header.value("op").toString();
        const auto request = header.value("request").toULongLong();
        if (op == "ready")
        {
            _host->finished(request);
            _pythonReady = true;
            _ready       = _activatingChildren == 0;
            return;
        }
        if (op == "error")
        {
            _host->finished(request);
            _host->fault(header.value("error").toString());
            return;
        }
        if (op == "fault")
        {
            _pythonStopped     = true;
            const auto pending = std::move(_pending);
            _pending.clear();
            if (!_stopped)
            {
                const auto                error = header.value("error").toString();
                QPointer<ScriptProcessor> guard(this);
                for (const auto& invocation : pending)
                {
                    if (invocation.callbacks.completed)
                    {
                        invocation.callbacks.completed(error);
                    }
                    if (!guard)
                    {
                        return;
                    }
                }
                if (pending.isEmpty())
                {
                    publishError(error);
                }
                if (!guard)
                {
                    return;
                }
            }
            _finishCancel();
            return;
        }
        if (op == "cancelled")
        {
            _host->finished(request);
            _pythonStopped = true;
            _finishCancel();
            return;
        }
        if (_stopped)
        {
            return;
        }
        if (op == "call")
        {
            _call(header, data);
            return;
        }
        if (op == "output")
        {
            const int port = header.value("port").toInt();
            if (port < 0 || port >= outputCount())
            {
                _host->fault("Python returned an invalid output port");
                return;
            }
            const auto sendId = header.value("send").toULongLong();
            if (header.value("send").typeId() == QMetaType::QString || header.value("send").toDouble() != double(sendId)
                || sendId > 9007199254740991ULL || !sendId || sendId <= _lastSend || _credits.contains(sendId)
                || _credits.size() >= _limits.maxChunks || data.size() > _limits.maxBytes - _creditBytes)
            {
                _host->fault("Invalid Python output credit or queue limit exceeded");
                return;
            }
            _lastSend              = sendId;
            const auto finalResult = header.value("final").toBool();
            if (finalResult && (!request || !_pending.contains(request) || _pending.value(request).chunks))
            {
                _host->fault("Invalid single Python result");
                return;
            }
            if (request)
            {
                auto it = _pending.find(request);
                if (it == _pending.end())
                {
                    _host->fault("Stale Python output request");
                    return;
                }
                if (++it->chunks > _limits.maxSteps || data.size() > _limits.maxBytes - it->bytes)
                {
                    _host->fault("Python packet output exceeded its expansion limit");
                    return;
                }
                it->bytes += data.size();
            }
            _creditBytes += data.size();
            _credits.insert(sendId,
                            {
                                {QByteArray(data.constData(), data.size()), port},
                                request,
                                finalResult
            });
            _deliverCredit(sendId);
        }

        else if (op == "done")
        {
            for (const auto& credit : std::as_const(_credits))
            {
                if (credit.request == request)
                {
                    _host->fault("Python completed before output admission");
                    return;
                }
            }
            _complete(request, header.value("error").toString());
        }
    }
    void _call(const QVariantMap& header, const QByteArray& bytes)
    {
        const auto alias   = header.value("alias").toString();
        const auto request = header.value("request").toULongLong();
        if (!_children.contains(alias))
        {
            _host->send({
                {     "op",                  "call_done"},
                {   "node",                          _id},
                {"request",           qlonglong(request)},
                {  "error", "Undeclared child processor"}
            });
            return;
        }
        if (_childCalls.size() >= 256 || bytes.size() > _limits.maxBytes * 4 - _queuedCallBytes)
        {
            _host->fault("Python child call queue exceeded its admission limit");
            return;
        }
        _childCalls.insert(request);
        _queuedCallBytes += bytes.size();
        _queuedCalls.enqueue({
            alias,
            request,
            {QByteArray(bytes.constData(), bytes.size()), header.value("port").toInt()}
        });
        if (!_retryTimer.isActive())
        {
            _retryTimer.start();
        }
    }
    void _retryCalls()
    {
        if (_stopped || !_host->failure.isEmpty())
        {
            _retryTimer.stop();
            _queuedCalls.clear();
            _childCalls.clear();
            _queuedCallBytes = 0;
            return;
        }
        QPointer<ScriptProcessor> guard(this);
        const int                 attempts = std::min<int>(64, _queuedCalls.size());
        for (int index = 0; index < attempts; ++index)
        {
            auto call           = _queuedCalls.dequeue();
            _queuedCallBytes   -= call.input.bytes.size();
            const auto request  = call.request;
            auto       outputs  = std::make_shared<qsizetype>(0);
            auto       chunks   = std::make_shared<qsizetype>(0);
            const auto child    = _children.value(call.alias);
            const auto result   = child->accept(call.input,
                                                {[guard, request, outputs, chunks](Chunk output) {
                                                   if (!guard || guard->_stopped)
                                                   {
                                                       return;
                                                   }
                                                   if (++*chunks > guard->_limits.maxChunks
                                                       || output.bytes.size() > guard->_limits.maxBytes - *outputs)
                                                   {
                                                       guard->_host->fault(
                                                           "Native child output exceeded Python call limits");
                                                       return;
                                                   }
                                                   *outputs += output.bytes.size();
                                                   guard->_host->send(
                                                       {
                                                           {     "op",      "call_output"},
                                                           {   "node",         guard->_id},
                                                           {"request", qlonglong(request)},
                                                           {   "port",        output.port}
                                                   },
                                                       output.bytes);
                                                 },
                                                 [guard, request](QString error) {
                                                   if (guard && !guard->_stopped)
                                                   {
                                                       guard->_childCalls.remove(request);
                                                       guard->_host->send({
                                                           {     "op",        "call_done"},
                                                           {   "node",         guard->_id},
                                                           {"request", qlonglong(request)},
                                                           {  "error",              error}
                                                       });
                                                   }
                                                 }});
            // Child callbacks may synchronously fault, cancel or destroy the parent.
            if (!guard || guard->_stopped || !guard->_host->failure.isEmpty())
            {
                return;
            }
            if (result == AcceptResult::WouldBlock)
            {
                _queuedCallBytes += call.input.bytes.size();
                _queuedCalls.enqueue(std::move(call));
            }
            else if (result == AcceptResult::Rejected)
            {
                _childCalls.remove(request);
                _host->send({
                    {     "op",                   "call_done"},
                    {   "node",                           _id},
                    {"request",            qlonglong(request)},
                    {  "error", "Native child rejected input"}
                });
                if (!guard || guard->_stopped || !guard->_host->failure.isEmpty())
                {
                    return;
                }
            }
        }
        if (_queuedCalls.isEmpty())
        {
            _retryTimer.stop();
        }
    }
};
std::unique_ptr<Processor> createScript(const std::shared_ptr<EmbeddedService>&       runtime,
                                        const QVariantMap&                            source,
                                        const QVariantMap&                            parameters,
                                        const ProcessorCatalog::Provider::References& references,
                                        const Processor::Limits&                      limits,
                                        QString*                                      error,
                                        const QVariantMap&                            reportedConfiguration = {})
{
    if (!executionMode(source, error))
    {
        return {};
    }
    if (source.value("executionMode", "process") == "embedded")
    {
        const auto resolved = sourceForExecution(source, limits.directory, error);
        return resolved.isEmpty() ? std::unique_ptr<Processor> {} :
                                    runtime->create(resolved, parameters, limits, reportedConfiguration, error);
    }
    const auto graphId = limits.executionId.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) :
                                                        limits.executionId;
    auto       python  = source.value("python").toString();
    if (python.isEmpty())
    {
        python = Codeflow::defaultPython();
    }
    graphHosts.removeIf([](const auto& entry) { return entry.value().expired(); });
    auto host = graphHosts.value(graphId).lock();
    if (host && host->python != python)
    {
        fail(error, "Codeflow nodes in one diagram must use the same Python environment");
        return {};
    }
    if (!host)
    {
        host = std::make_shared<Host>(python, limits.maxBytes);
        if (!host->start(error))
        {
            return {};
        }
        graphHosts.insert(graphId, host);
    }
    auto result = std::make_unique<ScriptProcessor>(host,
                                                    source,
                                                    parameters,
                                                    references,
                                                    limits,
                                                    limits.directory,
                                                    reportedConfiguration);
    if (!result->start(error))
    {
        return {};
    }
    return result;
}

QVariantMap templateDescription(int channels)
{
    const QVariantMap property {
        {           "type",                               "string"},
        {          "title",                               "Prefix"},
        {        "default",                                     ""},
        {"x-settings-path",                               "prefix"},
        {    "description", "UTF-8 text prepended to each packet."},
        {        "x-order",                                      0}
    };
    const QVariantMap schema {
        {   "$schema", "http://json-schema.org/draft-07/schema#"},
        {      "type",                                  "object"},
        {"properties",        QVariantMap {{"prefix", property}}},
        {  "required",                   QVariantList {"prefix"}}
    };
    const auto port = [](const QString& id, const QString& title, const QString& flow) {
        return QVariantMap {
            {   "id",      id},
            {"title",   title},
            { "flow",    flow},
            { "type", "bytes"}
        };
    };
    QVariantList inputs {port("incoming", "Data", "rx")};
    QVariantList outputs {port("outgoing", "Data", "rx")};
    if (channels == 2)
    {
        inputs  = {port("rx_in", "Wire", "rx"), port("tx_in", "Data", "tx")};
        outputs = {port("rx_out", "Data", "rx"), port("tx_out", "Wire", "tx")};
    }
    return {
        {"className",                   "Codeflow"},
        {    "title",                   "Codeflow"},
        {   "inputs",                       inputs},
        {  "outputs",                      outputs},
        {   "schema",                       schema},
        { "defaults", QVariantMap {{"prefix", ""}}},
        {    "nodes",               QVariantMap {}}
    };
}
} // namespace

bool Codeflow::isInline(const QString& id)
{
    return id == "native.python-code" || id == "native.duplex-python-code";
}

QVariantMap Codeflow::inlineDefinition(const QString&     id,
                                       const QString&     title,
                                       int                channels,
                                       const QVariantMap& configuration)
{
    if (channels != 1 && channels != 2)
    {
        return {};
    }
    auto source = configuration.value("source").toMap();
    source.remove("file");
    source.remove("digest");
    if (!source.contains("code"))
    {
        source.insert("code", templateSource(channels));
    }
    auto description = source.value("description").toMap();
    if (description.isEmpty())
    {
        description = templateDescription(channels);
    }
    auto result         = definition(id, title, source, description);
    auto embeddedSource = result.value("source").toMap();
    embeddedSource.remove("digest");
    result.insert("source", embeddedSource);
    result.insert("defaults", configuration.value("parameters", description.value("defaults")));
    return result;
}

QVariantMap Codeflow::inlineConfiguration(const QVariantMap& definition)
{
    auto source = definition.value("source").toMap();
    source.remove("file");
    source.remove("digest");
    return {
        {    "source",                               source},
        {"parameters", definition.value("defaults").toMap()}
    };
}

ProcessorCatalog::Type Codeflow::inlineType(int channels, std::shared_ptr<EmbeddedService> runtime)
{
    if (!runtime)
    {
        runtime = std::make_shared<EmbeddedService>();
    }
    if (channels != 1 && channels != 2)
    {
        throw std::invalid_argument("Inline Python requires one or two channels");
    }
    termaster::lineflow::NodeType<Codeflow> node;
    node.id(channels == 1 ? "native.python-code" : "native.duplex-python-code")
        .name(channels == 1 ? QStringLiteral("Python Code (1\u00d71)") : QStringLiteral("Python Code (2\u00d72)"))
        .group("General")
        .description(channels == 1 ? "Run Python on incoming packets." : "Process Rx and Tx independently with Python.")
        .documentation(
            channels == 1 ?
                "## Usage\n\nEdit the Python handler and run Check before applying changes.\n\n## Example\n\nThe template adds a UTF-8 prefix. With A as prefix, 00 FF becomes 41 00 FF. Packet boundaries are preserved." :
                "## Usage\n\nEdit the Rx and Tx handlers and run Check before applying changes.\n\n## Example\n\nWith A as prefix, Rx 00 FF becomes 41 00 FF. The template passes Tx unchanged.")
        .help("processing.codeflow");
    const QVariantMap editor {
        {"inlineCode",       true},
        {  "channels",   channels},
        {"sourceKind", "codeflow"},
        {  "iconName",     "Code"}
    };
    node.settingsSchema(
        QJsonDocument::fromVariant(
            QVariantMap {
                {    "version",                                                  1                               },
                {       "type",                                                       "termaster.settings-schema"},
                {"description",                                             "Inline Python source and parameters"},
                {    "content",
                 QVariantMap {{"type", "object"}, {"properties", QVariantMap {}}, {"additionalProperties", true}}}
    })
            .toJson(QJsonDocument::Compact));
    // Descriptor maps are occurrence snapshots. Keeping them out of catalog
    // defaults avoids recursive overlays retaining fields from the template.
    const QVariantMap defaults {
        {    "source", QVariantMap {{"code", templateSource(channels)}}},
        {"parameters",                                   QVariantMap {}}
    };
    auto factory = [channels,
                    runtime](const QVariantMap& configuration, const Processor::Limits& limits, QString* error) {
        for (const auto& key : {QStringLiteral("source"), QStringLiteral("parameters")})
        {
            if (configuration.contains(key) && configuration.value(key).typeId() != QMetaType::QVariantMap)
            {
                fail(error, "Inline Python Code " + key + " must be a mapping");
                return std::unique_ptr<Processor> {};
            }
        }
        const auto suppliedSource = configuration.value("source").toMap();
        for (const auto& key : {QStringLiteral("code"),
                                QStringLiteral("className"),
                                QStringLiteral("python"),
                                QStringLiteral("executionMode"),
                                QStringLiteral("file"),
                                QStringLiteral("digest")})
        {
            if (suppliedSource.contains(key) && suppliedSource.value(key).typeId() != QMetaType::QString)
            {
                fail(error, "Inline Python Code source." + key + " must be a string");
                return std::unique_ptr<Processor> {};
            }
        }
        if (suppliedSource.contains("description")
            && suppliedSource.value("description").typeId() != QMetaType::QVariantMap)
        {
            fail(error, "Inline Python Code source.description must be a mapping");
            return std::unique_ptr<Processor> {};
        }
        if (suppliedSource.contains("code")
            && (suppliedSource.value("code").toString().isEmpty()
                || suppliedSource.value("code").toString().toUtf8().size() > maxSource))
        {
            fail(error, "Inline Python Code source.code must contain 1 byte to 2 MiB of UTF-8 text");
            return std::unique_ptr<Processor> {};
        }
        const auto baseline    = inlineDefinition({}, {}, channels, configuration);
        const auto resolved    = inlineConfiguration(baseline);
        const auto source      = resolved.value("source").toMap();
        const auto description = source.value("description").toMap();
        const auto inputs      = description.value("inputs").toList();
        const auto outputs     = description.value("outputs").toList();
        if (inputs.size() != channels || outputs.size() != channels)
        {
            fail(error, "Inline Python Code ports must match the selected 1x1 or 2x2 node");
            return std::unique_ptr<Processor> {};
        }
        if (!description.value("nodes").toMap().isEmpty())
        {
            fail(error,
                 "Inline Python Code does not support declared Node children; publish a workspace Codeflow instead");
            return std::unique_ptr<Processor> {};
        }
        auto reported = configuration;
        reported.insert("source", source);
        reported.insert("parameters", resolved.value("parameters"));
        return createScript(runtime, source, resolved.value("parameters").toMap(), {}, limits, error, reported);
    };
    return std::move(node).provider(channels == 1 ? QStringList {"Data"} : QStringList {"Wire", "Data"},
                                    channels == 1 ? QStringList {"Data"} : QStringList {"Data", "Wire"},
                                    defaults,
                                    editor,
                                    std::move(factory));
}

QString Codeflow::defaultPython()
{
    const auto configured = qEnvironmentVariable("TERMASTER_PYTHON");
    if (!configured.isEmpty())
    {
        return configured;
    }
#ifdef TERMASTER_PYTHON_DEFAULT
    if (QFileInfo::exists(QStringLiteral(TERMASTER_PYTHON_DEFAULT)))
    {
        return QStringLiteral(TERMASTER_PYTHON_DEFAULT);
    }
#endif
    auto result = QStandardPaths::findExecutable("python3");
    return result.isEmpty() ? QStandardPaths::findExecutable("python") : result;
}

QString Codeflow::hostScript()
{
    QString moduleDirectory = QCoreApplication::applicationDirPath();
    bool    libraryModule   = false;
#ifdef Q_OS_WIN
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Codeflow::hostScript),
                           &module))
    {
        wchar_t    buffer[32768];
        const auto size = GetModuleFileNameW(module, buffer, 32768);
        if (size)
        {
            const QFileInfo moduleFile(QString::fromWCharArray(buffer, int(size)));
            moduleDirectory = moduleFile.absolutePath();
            libraryModule   = moduleFile.suffix().compare("dll", Qt::CaseInsensitive) == 0;
        }
    }
#endif
    const auto installed = QDir(moduleDirectory).filePath("Python/CodeflowHost.py");
    if (libraryModule && QFileInfo::exists(installed))
    {
        return installed;
    }
#ifdef TERMASTER_PYTHON_RUNTIME
    return QStringLiteral(TERMASTER_PYTHON_RUNTIME) + "/CodeflowHost.py";
#else
    return installed;
#endif
}

QString Codeflow::templateSource(int channels)
{
    if (channels == 1)
    {
        return QStringLiteral(
            "from termaster import Processor, Property, Input, Output, handles\n\n\nclass Codeflow(Processor):\n"
            "    \"\"\"## Usage\n\n    Prepend UTF-8 text to each packet.\n\n"
            "    ## Example\n\n    Empty prefix preserves input 00 FF. Payload bytes are unchanged.\n    \"\"\"\n"
            "    prefix = Property(str, default=\"\", title=\"Prefix\", description=\"UTF-8 text prepended to each packet.\")\n"
            "    incoming = Input(bytes, title=\"Data\")\n    outgoing = Output(bytes, title=\"Data\")\n\n"
            "    @handles(incoming, output=outgoing)\n    def process(self, data: bytes):\n        return self.prefix.encode(\"utf-8\") + data\n");
    }
    return QStringLiteral(
        "from termaster import Processor, Property, Input, Output, handles\n\n\nclass Codeflow(Processor):\n"
        "    \"\"\"## Usage\n\n    Prepend UTF-8 text on Rx; preserve Tx packets.\n\n"
        "    ## Example\n\n    Empty prefix preserves input 00 FF. Payload bytes are unchanged.\n    \"\"\"\n"
        "    prefix = Property(str, default=\"\", title=\"Prefix\", description=\"UTF-8 text prepended to each packet.\")\n"
        "    rx_in = Input(bytes, title=\"Wire\", flow=\"rx\")\n    rx_out = Output(bytes, title=\"Data\", flow=\"rx\")\n"
        "    tx_in = Input(bytes, title=\"Data\", flow=\"tx\")\n    tx_out = Output(bytes, title=\"Wire\", flow=\"tx\")\n\n"
        "    @handles(rx_in, output=rx_out)\n    def receive(self, data: bytes):\n        return self.prefix.encode(\"utf-8\") + data\n\n"
        "    @handles(tx_in, output=tx_out)\n    def transmit(self, data: bytes):\n        return data\n");
}

QVariantMap Codeflow::inspect(const QVariantMap& input, QString* error, std::shared_ptr<std::atomic_bool> cancelled)
{
    if (error)
    {
        error->clear();
    }
    auto unchecked = input;
    unchecked.remove("description");
    if (!executionMode(unchecked, error))
    {
        return {};
    }
    const auto directory = input.value("directory").toString();
    auto       source    = sourceForExecution(input, directory, error);
    if (source.isEmpty())
    {
        return {};
    }
    auto host = std::make_shared<Host>(source.value("python", defaultPython()).toString(), 1024 * 1024);
    if (!host->start(error))
    {
        return {};
    }
    const auto reply = host->blocking(
        {
            {       "op", "describe"},
            {   "source",     source},
            {"directory",  directory}
    },
        timeout(source, "startupTimeoutMs", 3500),
        error,
        cancelled);
    const auto description = reply.value("description").toMap();
    source.insert("description", description);
    if (!executionMode(source, error))
    {
        return {};
    }
    return description;
}

QVariantMap Codeflow::definition(const QString&     id,
                                 const QString&     title,
                                 const QVariantMap& source,
                                 const QVariantMap& description)
{
    QVariantMap envelope {
        {    "version",                             1},
        {       "type",   "termaster.settings-schema"},
        {"description", "Python processor properties"},
        {    "content",   description.value("schema")}
    };
    auto stored = source;
    stored.insert("executionMode", source.value("executionMode", "process"));
    stored.remove("directory");
    stored.remove("testDefinitions");
    stored.insert("description", description);
    stored.insert("className", description.value("className"));
    stored.insert("digest",
                  QString::fromLatin1(
                      QCryptographicHash::hash(source.value("code").toString().toUtf8(), QCryptographicHash::Sha256)
                          .toHex()));
    QVariantList inputs;
    QVariantList outputs;
    for (const auto& port : description.value("inputs").toList())
    {
        inputs.append(port.toMap().value("title").toString());
    }
    for (const auto& port : description.value("outputs").toList())
    {
        outputs.append(port.toMap().value("title").toString());
    }
    QStringList references;
    for (const auto& child : description.value("nodes").toMap())
    {
        references.append(child.toMap().value("id").toString());
    }
    references.removeDuplicates();
    auto editor = description.value("metadata").toMap();
    editor.insert("documentation", description.value("documentation"));
    const auto guide = editor.take("help_topic").toString();
    editor.insert("helpTopic", guide.isEmpty() ? QStringLiteral("processing.codeflow") : guide);
    editor.remove("documentation_file");
    editor.insert("sourceKind", "codeflow");
    editor.insert("iconName", "Code");
    return {
        {            "id",                                                                                     id},
        {          "name",                                                                                  title},
        {          "kind",                                                                             "codeflow"},
        {         "group",                                                                               "Python"},
        {        "source",                                                                                 stored},
        {"settingsSchema", QString::fromUtf8(QJsonDocument::fromVariant(envelope).toJson(QJsonDocument::Compact))},
        {      "defaults",                                                          description.value("defaults")},
        {    "inputCount",                                                                          inputs.size()},
        {   "outputCount",                                                                         outputs.size()},
        {    "inputNames",                                                                                 inputs},
        {   "outputNames",                                                                                outputs},
        {    "references",                                                          QVariant(references).toList()},
        {        "editor",                                                                                 editor}
    };
}

ProcessorCatalog::Provider Codeflow::provider(std::shared_ptr<EmbeddedService> runtime)
{
    if (!runtime)
    {
        runtime = std::make_shared<EmbeddedService>();
    }
    ProcessorCatalog::Provider provider;
    provider.validate = [](const QVariantMap& source, QString* error) {
        if (!executionMode(source, error))
        {
            return false;
        }
        const auto description = source.value("description").toMap();
        const auto inputs      = description.value("inputs").toList().size();
        if (inputs < 1 || inputs > 2 || description.value("outputs").toList().size() != inputs
            || source.value("code").toString().toUtf8().size() > maxSource || source.value("code").toString().isEmpty())
        {
            return fail(error, "Codeflow requires checked Python source and a 1x1 or 2x2 byte interface");
        }
        if (description.value("schema").typeId() != QMetaType::QVariantMap
            || QJsonDocument::fromVariant(description).toJson(QJsonDocument::Compact).size() > 1024 * 1024)
        {
            return fail(error, "Invalid or oversized Python descriptor");
        }
        return true;
    };
    provider.prepare = [runtime](const QVariantMap& source,
                                 const QVariantMap&,
                                 const ProcessorCatalog::Provider::References& references,
                                 const Processor::Limits&,
                                 QString*) -> ProcessorCatalog::Type::Factory {
        return [source, references, runtime](const QVariantMap&       parameters,
                                             const Processor::Limits& limits,
                                             QString*                 error) -> std::unique_ptr<Processor> {
            return createScript(runtime, source, parameters, references, limits, error);
        };
    };
    provider.sourceTools = sourceTools();
    return provider;
}

void Codeflow::registerProvider(ProcessorCatalog& catalog, const QString& owner)
{
    const auto runtime = std::make_shared<EmbeddedService>();
    catalog.registerProvider(owner, "codeflow", provider(runtime));
    catalog.registerType(owner, inlineType(1, runtime));
    catalog.registerType(owner, inlineType(2, runtime));
}

std::shared_ptr<const ProcessorCatalog::SourceTools> Codeflow::sourceTools()
{
    auto tools                  = std::make_shared<ProcessorCatalog::SourceTools>();
    tools->defaultExecutionMode = "process";
    tools->executionModes       = {
        {"process",
         "Separate process", "Runs in a separate Python process with enforced deadlines and process-tree cleanup. Supports virtual environments and Node children."},
        {"embedded",
         "Embedded", "Runs inside Termaster using the configured base CPython installation. No process isolation or enforced timeout; cancellation requires cooperative Python/native code. Virtual environments and Node children are unsupported.",
         false}
    };
    tools->kind                = "codeflow";
    tools->title               = "Codeflow";
    tools->inlineTitle         = "Python Code";
    tools->runtimeKey          = "python";
    tools->fileFilter          = "Python (*.py);;All files (*)";
    tools->defaultFile         = "main.py";
    tools->defaultClass        = "Codeflow";
    tools->runtimeTitle        = "Python executable";
    tools->helpTopic           = "processing.codeflow";
    tools->iconName            = "Code";
    tools->newActionId         = "Workspace.Codeflow";
    tools->newActionTitle      = "New Codeflow…";
    tools->lineComment         = "#";
    tools->indentAfter         = ":";
    tools->defaultRuntime      = defaultPython;
    tools->templateSource      = templateSource;
    tools->inspect             = inspect;
    tools->definition          = definition;
    tools->inlineDefinition    = inlineDefinition;
    tools->inlineConfiguration = inlineConfiguration;
    tools->highlighter         = createPythonHighlighter;
    tools->validateInline      = [](const QVariantMap& description, QString* error) {
        return description.value("nodes").toMap().isEmpty()
            || fail(error, "Declared Node children require a published workspace Codeflow");
    };
    ProcessorCatalog::SourceTools::EnvironmentAction environment;
    environment.title     = "Create virtual environment…";
    environment.directory = true;
    environment.arguments = [](const QString& target, const QStringList&) {
        return QStringList {"-m", "venv", target};
    };
    environment.resultingExecutable = [](const QString& target) {
#ifdef Q_OS_WIN
        return QDir(target).filePath("Scripts/python.exe");
#else
        return QDir(target).filePath("bin/python");
#endif
    };
    tools->environmentActions.append(environment);
    ProcessorCatalog::SourceTools::EnvironmentAction packages;
    packages.title      = "Install local packages…";
    packages.fileFilter = "Python packages (*.whl *.zip *.gz)";
    packages.arguments  = [](const QString&, const QStringList& files) {
        return QStringList {"-m", "pip", "install", "--no-index", "--no-deps", "--"} + files;
    };
    tools->environmentActions.append(packages);
    return tools;
}
