#define PY_SSIZE_T_CLEAN
// clang-format off
// The optional CPython installation uses its release ABI in both Qt configurations.
#include <cstdio>
#ifdef _DEBUG
#define TERMASTER_RESTORE_DEBUG
#undef _DEBUG
#endif
#include <Python.h>
#ifdef TERMASTER_RESTORE_DEBUG
#define _DEBUG
#undef TERMASTER_RESTORE_DEBUG
#endif
#include "EmbeddedRuntime.h"
// clang-format on
#include <QFile>
#include <QJsonDocument>
#include <QMap>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <vector>

namespace
{
struct State
{
    PyObject*        engineClass = nullptr;
    PyThreadState*   saved       = nullptr;
    QThread*         owner       = nullptr;
    std::atomic<int> instances   = 0;
    QString          version;
};

// CPython's process-wide interpreter has one explicit owner, not one per node.
State* active = nullptr;

class Gil
{
public:
    Gil() : _state(PyGILState_Ensure())
    {
    }
    ~Gil()
    {
        PyGILState_Release(_state);
    }

private:
    PyGILState_STATE _state;
};

struct Decref
{
    void operator()(PyObject* object) const
    {
        Py_XDECREF(object);
    }
};
using Object = std::unique_ptr<PyObject, Decref>;

QString text(PyObject* object)
{
    if (!object)
    {
        return {};
    }
    const auto value = PyUnicode_AsUTF8(object);
    return value ? QString::fromUtf8(value) : QString {};
}

QString pythonError()
{
    PyObject* type  = nullptr;
    PyObject* value = nullptr;
    PyObject* trace = nullptr;
    PyErr_Fetch(&type, &value, &trace);
    PyErr_NormalizeException(&type, &value, &trace);
    Object  ownedType(type);
    Object  ownedValue(value);
    Object  ownedTrace(trace);
    Object  module(PyImport_ImportModule("traceback"));
    Object  formatter(module ? PyObject_GetAttrString(module.get(), "format_exception") : nullptr);
    Object  lines(formatter ? PyObject_CallFunctionObjArgs(formatter.get(),
                                                           type ? type : Py_None,
                                                           value ? value : Py_None,
                                                           trace ? trace : Py_None,
                                                           nullptr) :
                              nullptr);
    Object  separator(PyUnicode_FromString(""));
    Object  joined(lines ? PyUnicode_Join(separator.get(), lines.get()) : nullptr);
    QString result = text(joined.get());
    if (result.isEmpty())
    {
        PyErr_Clear();
        Object message(value ? PyObject_Str(value) : nullptr);
        result = text(message.get());
    }
    PyErr_Clear();
    return result.right(32768);
}

Object mapping(const QVariantMap& map)
{
    Object     json(PyImport_ImportModule("json"));
    Object     loads(json ? PyObject_GetAttrString(json.get(), "loads") : nullptr);
    const auto bytes = QJsonDocument::fromVariant(map).toJson(QJsonDocument::Compact);
    return Object(loads ? PyObject_CallFunction(loads.get(), "s#", bytes.constData(), Py_ssize_t(bytes.size())) :
                          nullptr);
}

bool fail(QString* error, const QString& message)
{
    if (error)
    {
        *error = message;
    }
    return false;
}

class WithoutGil
{
public:
    WithoutGil() : _state(PyEval_SaveThread())
    {
    }
    ~WithoutGil()
    {
        PyEval_RestoreThread(_state);
    }

private:
    PyThreadState* _state;
};

class Adapter final : public Processor
{
public:
    Adapter(State* state, PyObject* engine, QVariantMap configuration, int ports, Limits limits) :
        _state(state), _engine(engine), _configuration(std::move(configuration)), _ports(ports), _limits(limits)
    {
        ++_state->instances;
        _timer.setInterval(1);
        connect(&_timer, &QTimer::timeout, this, [this] { _pump(); });
    }
    ~Adapter() override
    {
        _timer.stop();
        Gil gil;
        if (_wake)
        {
            *_wake = nullptr;
        }
        Py_XDECREF(_wakeRef);
        Py_DECREF(_engine);
        --_state->instances;
    }
    QVariantMap configuration() const override
    {
        return _configuration;
    }
    QString diagnostics() const override
    {
        return _diagnostics;
    }
    int inputCount() const override
    {
        return _ports;
    }
    int outputCount() const override
    {
        return _ports;
    }
    bool begin(QString* error)
    {
        // A foreign Python producer only posts a wakeup. Access to the capsule
        // and retirement of its adapter pointer are serialized by the GIL.
        static PyMethodDef notify {"notify", &_notify, METH_NOARGS, nullptr};
        Object             context(PyObject_GetAttrString(_engine, "context"));
        if (!context)
        {
            return fail(error, pythonError());
        }
        auto   ref = std::make_unique<Adapter*>(this);
        Object capsule(PyCapsule_New(ref.get(), "termaster.wake", [](PyObject* obj) {
            delete static_cast<Adapter**>(PyCapsule_GetPointer(obj, "termaster.wake"));
        }));
        if (!capsule)
        {
            return fail(error, pythonError());
        }
        auto*  wake = ref.release();
        Object callback(PyCFunction_New(&notify, capsule.get()));
        if (!callback || PyObject_SetAttrString(context.get(), "_notify", callback.get()) < 0)
        {
            return fail(error, pythonError());
        }
        _wake    = wake;
        _wakeRef = capsule.release();
        // Start only after the factory returns and the executor subscribes to
        // output/error channels. Synchronous start failures must be observable.
        _timer.start();
        return true;
    }

    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        if (QThread::currentThread() != thread() || _stopping || !_failure.isEmpty() || input.port < 0
            || input.port >= _ports || input.bytes.size() > _limits.maxBytes)
        {
            return AcceptResult::Rejected;
        }
        if (!_ready || _occupied.contains(input.port))
        {
            return AcceptResult::WouldBlock;
        }
        Gil        gil;
        const auto request = ++_sequence;
        Object     bytes(PyBytes_FromStringAndSize(input.bytes.constData(), Py_ssize_t(input.bytes.size())));
        Object     accepted(bytes ? PyObject_CallMethod(_engine, "accept", "iOK", input.port, bytes.get(), request) :
                                    nullptr);
        if (!accepted)
        {
            _failure = pythonError();
            return AcceptResult::Rejected;
        }
        if (PyObject_IsTrue(accepted.get()) != 1)
        {
            return AcceptResult::WouldBlock;
        }
        _pending.insert(request, std::move(callbacks));
        _occupied.insert(input.port, request);
        _pump();
        return AcceptResult::Accepted;
    }

    void cancel(std::function<void()> ready) override
    {
        if (QThread::currentThread() != thread())
        {
            QMetaObject::invokeMethod(
                this,
                [this, ready = std::move(ready)]() mutable { cancel(std::move(ready)); },
                Qt::QueuedConnection);
            return;
        }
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
        if (_stopping)
        {
            return;
        }
        _stopping = true;
        _sends.clear();
        _sendBytes = 0;
        _pending.clear();
        _occupied.clear();
        setOutputHandler({});
        setErrorHandler({});
        Gil    gil;
        Object result(PyObject_CallMethod(_engine, "cancel", nullptr));
        if (!result)
        {
            _failure = pythonError();
        }
        _timer.start();
        _pump();
    }

private:
    Adapter**                          _wake    = nullptr;
    PyObject*                          _wakeRef = nullptr;
    State*                             _state;
    PyObject*                          _engine;
    QVariantMap                        _configuration;
    int                                _ports;
    Limits                             _limits;
    QTimer                             _timer;
    QMap<quint64, Callbacks>           _pending;
    QMap<int, quint64>                 _occupied;
    std::vector<std::function<void()>> _cancelled;
    quint64                            _sequence = 0;
    QString                            _failure;
    QString                            _diagnostics;
    bool                               _ready     = false;
    bool                               _stopping  = false;
    bool                               _quiescent = false;
    bool                               _pumping   = false;

    struct Send
    {
        Chunk   chunk;
        quint64 request     = 0;
        bool    queued      = false;
        bool    finalResult = false;
    };
    QMap<quint64, Send> _sends;
    qsizetype           _sendBytes = 0;

    void _ack(quint64 send, const QString& error)
    {
        Gil        gil;
        const auto text = error.toUtf8();
        Object     result(PyObject_CallMethod(_engine, "ack", "Ks", send, text.constData()));
        if (!result)
        {
            _failure = pythonError();
        }
        QTimer::singleShot(0, this, [this] { _pump(); });
    }
    void _trySend(quint64 send)
    {
        if (_stopping || !_sends.contains(send))
        {
            return;
        }
        const auto pending  = _sends.value(send);
        _sends[send].queued = false;
        for (auto it = _sends.cbegin(); it != _sends.cend() && it.key() < send; ++it)
        {
            if (it->chunk.port == pending.chunk.port)
            {
                return;
            }
        }
        QPointer<Adapter> guard(this);
        auto              wake = [guard, send] {
            if (!guard)
            {
                return;
            }
            QMetaObject::invokeMethod(
                guard,
                [guard, send] {
                    if (!guard || guard->_stopping || !guard->_sends.contains(send) || guard->_sends[send].queued)
                    {
                        return;
                    }
                    guard->_sends[send].queued = true;
                    QTimer::singleShot(0, guard, [guard, send] {
                        if (guard)
                        {
                            guard->_trySend(send);
                        }
                    });
                },
                Qt::QueuedConnection);
        };
        Admission status = Admission::Closed;
        if (!pending.request)
        {
            status = admitOutput(pending.chunk, std::move(wake));
        }
        else if (_pending.contains(pending.request))
        {
            const auto callbacks = _pending.value(pending.request);
            if (callbacks.admit)
            {
                status = callbacks.admit(pending.chunk, std::move(wake));
            }
            else
            {
                if (callbacks.output)
                {
                    callbacks.output(pending.chunk);
                }
                status = Admission::Accepted;
            }
        }
        if (!guard || _stopping || !_sends.contains(send))
        {
            return;
        }
        if (status == Admission::WouldBlock)
        {
            return;
        }
        _sendBytes -= pending.chunk.bytes.size();
        _sends.remove(send);
        const auto error = status == Admission::Accepted ? QString {} :
                                                           QStringLiteral("Embedded output consumer closed");
        _ack(send, error);
        for (auto it = _sends.cbegin(); it != _sends.cend(); ++it)
        {
            if (it->chunk.port == pending.chunk.port)
            {
                const auto next = it.key();
                QTimer::singleShot(0, this, [this, next] { _trySend(next); });
                break;
            }
        }
        if (pending.finalResult)
        {
            _complete(pending.request, error);
        }
    }

    void _complete(quint64 request, const QString& error)
    {
        const auto callbacks = _pending.take(request);
        _occupied.removeIf([request](auto it) { return it.value() == request; });
        if (callbacks.completed)
        {
            callbacks.completed(error);
        }
    }

    static PyObject* _notify(PyObject* capsule, PyObject*)
    {
        auto** ref = static_cast<Adapter**>(PyCapsule_GetPointer(capsule, "termaster.wake"));
        if (!ref)
        {
            return nullptr;
        }
        if (auto* adapter = *ref)
        {
            QMetaObject::invokeMethod(
                adapter,
                [adapter] {
                    if (!adapter->_stopping)
                    {
                        adapter->_pump();
                    }
                },
                Qt::QueuedConnection);
        }
        Py_RETURN_NONE;
    }

    void _pump()
    {
        if (_pumping || _quiescent)
        {
            return;
        }
        _pumping = true;
        Gil    gil;
        Object result(PyObject_CallMethod(_engine, "pump", nullptr));
        if (!result)
        {
            _failure = pythonError();
            _sends.clear();
            _sendBytes = 0;
            _pumping   = false;
            _timer.stop();
            const auto pending = std::move(_pending);
            _pending.clear();
            _occupied.clear();
            QPointer<Adapter> guard(this);
            const auto        failure = _failure;
            for (const auto& callbacks : pending)
            {
                if (callbacks.completed)
                {
                    WithoutGil released;
                    callbacks.completed(failure);
                }
                if (!guard)
                {
                    return;
                }
            }
            if (pending.isEmpty() && !_stopping)
            {
                WithoutGil released;
                publishError(failure);
            }
            return;
        }
        Object diagnostics(PyObject_GetAttrString(_engine, "diagnostics"));
        _diagnostics       = text(diagnostics.get());
        _ready             = PyObject_IsTrue(PyTuple_GetItem(result.get(), 1)) == 1;
        const bool stopped = PyObject_IsTrue(PyTuple_GetItem(result.get(), 2)) == 1;
        const bool busy    = PyObject_IsTrue(PyTuple_GetItem(result.get(), 3)) == 1;
        const auto failure = text(PyTuple_GetItem(result.get(), 4));
        if (!failure.isEmpty())
        {
            _failure = failure;
        }
        const auto        events = PyTuple_GetItem(result.get(), 0);
        QPointer<Adapter> guard(this);
        for (Py_ssize_t i = 0; i < PyList_Size(events); ++i)
        {
            const auto event   = PyList_GetItem(events, i);
            const auto kind    = text(PyTuple_GetItem(event, 0));
            const auto request = PyLong_AsUnsignedLongLong(PyTuple_GetItem(event, 1));
            if (_stopping)
            {
                continue;
            }
            if (kind == "output")
            {
                const int  port = int(PyLong_AsLong(PyTuple_GetItem(event, 2)));
                const auto data = PyTuple_GetItem(event, 3);
                Chunk      output {QByteArray(PyBytes_AsString(data), qsizetype(PyBytes_Size(data))), port};
                const auto send        = PyLong_AsUnsignedLongLong(PyTuple_GetItem(event, 4));
                const bool finalResult = PyObject_IsTrue(PyTuple_GetItem(event, 5)) == 1;
                if (port < 0 || port >= _ports || output.bytes.size() > _limits.maxBytes - _sendBytes
                    || _sends.size() >= _limits.maxChunks || _sends.contains(send))
                {
                    const auto error = QStringLiteral("Embedded pending output quota or port invalid");
                    _ack(send, error);
                    if (finalResult)
                    {
                        WithoutGil released;
                        _complete(request, error);
                    }
                }
                else
                {
                    _sendBytes += output.bytes.size();
                    _sends.insert(send, {std::move(output), request, false, finalResult});
                    WithoutGil released;
                    _trySend(send);
                }
            }
            else if (kind == "done")
            {
                const auto error = text(PyTuple_GetItem(event, 2));
                WithoutGil released;
                _complete(request, error);
            }
            if (!guard)
            {
                return;
            }
        }
        _pumping = false;
        if (stopped)
        {
            _quiescent = true;
            _timer.stop();
            const auto callbacks = std::move(_cancelled);
            for (const auto& callback : callbacks)
            {
                WithoutGil released;
                callback();
            }
            return;
        }
        if ((busy && failure.isEmpty()) || _stopping)
        {
            _timer.start();
        }
        else
        {
            _timer.stop();
        }
        if (!failure.isEmpty() && !_stopping)
        {
            WithoutGil released;
            publishError(failure);
        }
    }
};
} // namespace

struct EmbeddedRuntime::Data : State
{
};

EmbeddedRuntime::EmbeddedRuntime() : _data(std::make_unique<Data>())
{
}
EmbeddedRuntime::~EmbeddedRuntime()
{
    if (!finalize())
    {
        // Retain interpreter ownership rather than dangling references from live
        // workers after a violated owner shutdown contract.
        _data.release();
    }
}

bool EmbeddedRuntime::initialize(const QString& pythonHome,
                                 const QString& sdkRoot,
                                 const QString& hostFile,
                                 QString*       error)
{
    if (active || Py_IsInitialized())
    {
        return fail(error, "An embedded Python interpreter is already active");
    }
    QFile file(hostFile);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 2 * 1024 * 1024)
    {
        return fail(error, "Cannot read bounded embedded shim: " + hostFile);
    }
    const auto code = file.readAll();
    PyConfig   config;
    PyConfig_InitIsolatedConfig(&config);
    config.write_bytecode = 0;
    const auto home       = pythonHome.toStdWString();
    auto       status     = PyConfig_SetString(&config, &config.home, home.c_str());
    if (!PyStatus_Exception(status))
    {
        status = Py_InitializeFromConfig(&config);
    }
    QString initializationError;
    if (PyStatus_Exception(status))
    {
        initializationError = QString::fromUtf8(status.err_msg ? status.err_msg : "CPython initialization failed");
    }
    PyConfig_Clear(&config);
    if (!initializationError.isEmpty())
    {
        return fail(error, initializationError);
    }
    const auto root = sdkRoot.toUtf8();
    Object     path(PyUnicode_DecodeUTF8(root.constData(), root.size(), "strict"));
    bool       okay = path && PyList_Insert(PySys_GetObject("path"), 0, path.get()) == 0;
    Object     module(okay ? PyModule_New("_termaster_embedded_host") : nullptr);
    Object     executed(module ? PyRun_StringFlags(code.constData(),
                                                   Py_file_input,
                                                   PyModule_GetDict(module.get()),
                                                   PyModule_GetDict(module.get()),
                                                   nullptr) :
                                 nullptr);
    if (executed)
    {
        _data->engineClass = PyObject_GetAttrString(module.get(), "Engine");
    }
    const auto failure = _data->engineClass ? QString {} : pythonError();
    _data->owner       = QThread::currentThread();
    _data->version     = QString::fromUtf8(Py_GetVersion());
    // Destroy temporary Python references before releasing this thread's GIL.
    executed.reset();
    module.reset();
    path.reset();
    _data->saved = PyEval_SaveThread();
    active       = _data.get();
    if (!failure.isEmpty())
    {
        finalize();
        return fail(error, failure);
    }
    return true;
}

bool EmbeddedRuntime::finalize(QString* error)
{
    if (active != _data.get())
    {
        return true;
    }
    if (_data->instances != 0)
    {
        return fail(error, "Cancel and destroy embedded processors before finalization");
    }
    if (_data->owner != QThread::currentThread())
    {
        return fail(error, "Finalize Python on its initializing thread after workers join");
    }
    PyEval_RestoreThread(_data->saved);
    Py_CLEAR(_data->engineClass);
    const int result = Py_FinalizeEx();
    _data->saved     = nullptr;
    active           = nullptr;
    return result == 0 || fail(error, "CPython finalization failed");
}

std::unique_ptr<Processor> EmbeddedRuntime::create(const QVariantMap&       source,
                                                   const QVariantMap&       parameters,
                                                   const Processor::Limits& limits,
                                                   QString*                 error)
{
    if (!active)
    {
        fail(error, "Embedded Python is not initialized");
        return {};
    }
    Gil gil;
    if (active->instances >= limits.maxInstances)
    {
        fail(error, "Embedded processor instance limit exceeded");
        return {};
    }
    auto       sourceObject     = mapping(source);
    auto       parametersObject = mapping(parameters);
    auto       limitsObject     = mapping({
        { "maxBytes",  limits.maxBytes},
        {"maxChunks", limits.maxChunks}
    });
    const auto directory        = limits.directory.toUtf8();
    Object     directoryObject(PyUnicode_DecodeUTF8(directory.constData(), directory.size(), "strict"));
    Object     engine(sourceObject && parametersObject && limitsObject && directoryObject ?
                          PyObject_CallFunctionObjArgs(active->engineClass,
                                                       sourceObject.get(),
                                                       parametersObject.get(),
                                                       limitsObject.get(),
                                                       directoryObject.get(),
                                                       nullptr) :
                          nullptr);
    if (!engine)
    {
        fail(error, pythonError());
        return {};
    }
    Object    description(PyObject_GetAttrString(engine.get(), "description"));
    const int ports  = int(PyList_Size(PyDict_GetItemString(description.get(), "inputs")));
    auto      result = std::make_unique<Adapter>(active, engine.release(), parameters, ports, limits);
    if (!result->begin(error))
    {
        return {};
    }
    return result;
}

bool EmbeddedRuntime::initialized() const
{
    return active == _data.get();
}

QString EmbeddedRuntime::version() const
{
    return _data->version;
}
int EmbeddedRuntime::instanceCount() const
{
    return _data->instances.load();
}

extern "C" EmbeddedRuntime* termasterEmbeddedStart(const QString& home,
                                                   const QString& sdk,
                                                   const QString& host,
                                                   QString*       error)
{
    auto runtime = std::make_unique<EmbeddedRuntime>();
    return runtime->initialize(home, sdk, host, error) ? runtime.release() : nullptr;
}

extern "C" bool termasterEmbeddedStop(EmbeddedRuntime* runtime, QString* error)
{
    if (!runtime->finalize(error) && runtime->initialized())
    {
        return false;
    }
    delete runtime;
    return true;
}

extern "C" Processor* termasterEmbeddedCreate(const QVariantMap&       source,
                                              const QVariantMap&       parameters,
                                              const Processor::Limits& limits,
                                              QString*                 error)
{
    return EmbeddedRuntime::create(source, parameters, limits, error).release();
}
