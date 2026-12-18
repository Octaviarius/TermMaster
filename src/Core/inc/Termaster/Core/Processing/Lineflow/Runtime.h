#pragma once
#include <QScopeGuard>
#include <QThread>
#include <Termaster/Core/Processing/Lineflow/Node.h>
#include <Termaster/Core/Processing/Lineflow/Producers.h>
#include <Termaster/Core/Processing/Lineflow/Task.h>
#include <Termaster/Core/Processing/ProcessorCatalog.h>
#include <array>
#include <map>
#include <stdexcept>
#include <utility>

namespace termaster::lineflow
{
template <class T>
class NodeType;
template <class T>
class Runtime;

struct Packet
{
    quint64    request = 0;
    int        port    = 0;
    QByteArray data;
};

class Context
{
    template <class T>
    friend class Runtime;

public:
    const Packet* currentPacket() const
    {
        return _packet;
    }

    /** Monotonic time since construction, controlled by the runner when supplied. */
    qint64 elapsedNs() const
    {
        if (!_clock)
        {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - _start)
                .count();
        }
        const auto ms = _clock->milliseconds() - _origin;
        return std::min(ms, std::numeric_limits<qint64>::max() / 1000000) * 1000000;
    }

    bool cancelled() const
    {
        return _cancelled;
    }

    /** Attach a private graph during configuration. Callbacks run on the node owner thread. */
    void manage(std::function<void(std::function<void(QString)>)> activate,
                std::function<void(std::function<void()>)>        cancel)
    {
        if (_activate || !activate || !cancel || !_configuring)
        {
            throw std::logic_error("Expected one private graph during configuration");
        }
        _activate = std::move(activate);
        _cancel   = std::move(cancel);
    }

    void fail(QString reason)
    {
        if (!_cancelled && _fail && !reason.isEmpty())
        {
            _fail(std::move(reason));
        }
    }

    /** Reserve space for deterministic expansion before accepting an input packet. */
    void setInputLimit(qsizetype bytes)
    {
        if (!_configuring || bytes < 0 || bytes > _inputLimit)
        {
            throw std::invalid_argument("Invalid input limit or configuration already finished");
        }
        _inputLimit = bytes;
    }

    void createThread(detail::Producers::Work work)
    {
        if (!_producers)
        {
            throw std::logic_error("Producer requires a bound node");
        }
        _producers->add(std::move(work));
    }

    void createTask(Task<void> task)
    {
        if (!_submit || !task.handle())
        {
            throw std::invalid_argument("Expected a live Lineflow task");
        }
        _submit(std::move(task));
    }

    template <class Rep, class Period, class F>
    void timer(std::chrono::duration<Rep, Period> delay, F callback, bool repeat = false)
    {
        const auto ms = detail::milliseconds(delay);
        if (!ms)
        {
            throw std::invalid_argument("Timer delay must be positive");
        }
        createTask(_timer(std::chrono::milliseconds(ms), std::move(callback), repeat));
    }

    void log(const QString& message)
    {
        _diagnostics = message.left(1024);
    }

private:
    qsizetype                                         _inputLimit = 0;
    ManualClock*                                      _clock      = nullptr;
    qint64                                            _origin     = 0;
    std::chrono::steady_clock::time_point             _start      = std::chrono::steady_clock::now();
    detail::Producers*                                _producers  = nullptr;
    const Packet*                                     _packet     = nullptr;
    bool                                              _cancelled  = false;
    QString                                           _diagnostics;
    std::function<void(Task<void>)>                   _submit;
    bool                                              _configuring = true;
    std::function<void(std::function<void(QString)>)> _activate;
    std::function<void(std::function<void()>)>        _cancel;
    std::function<void(QString)>                      _fail;

    template <class F>
    Task<void> _timer(std::chrono::milliseconds delay, F callback, bool repeat)
    {
        do
        {
            co_await sleep(delay);
            if constexpr (std::same_as<std::invoke_result_t<F&>, void>)
            {
                callback();
            }
            else
            {
                co_await callback();
            }
        } while (repeat && !_cancelled);
    }
};

class Processor
{
    template <class T>
    friend class Runtime;

public:
    Processor() = default;
    Q_DISABLE_COPY_MOVE(Processor)

protected:
    Context& ctx()
    {
        return _context;
    }
    const Context& ctx() const
    {
        return _context;
    }

private:
    Context _context;
};

class Output
{
    template <class T>
    friend class Runtime;

public:
    Output() = default;
    Q_DISABLE_COPY_MOVE(Output)

    SendResult operator()(const QByteArray& data) const
    {
        return _send ? _send(data) : SendResult(SendStatus::Closed);
    }

private:
    std::function<SendResult(const QByteArray&)> _send;
};

/** One owner-thread invocation per input. The frozen plan never holds live node state. */
template <class T>
class Runtime final : public ::Processor
{
    using Plan = std::shared_ptr<const NodeType<T>>;
    struct Invocation
    {
        Packet    packet;
        qsizetype bytes   = 0;
        qsizetype packets = 0;
        bool      sent    = false;
    };

    struct Route
    {
        Callbacks callbacks;
        quint64   request  = 0;
        qsizetype pending  = 0;
        bool      finished = false;
        QString   error;
    };

    enum class Kind
    {
        Background,
        Start,
        Input,
        Stop
    };
    struct Job
    {
        Kind                         kind;
        Invocation                   call;
        std::function<void(QString)> ready;
        Task<void>                   task;
    };

public:
    static std::unique_ptr<::Processor> create(Plan                                          plan,
                                               const QVariantMap&                            config,
                                               const Limits&                                 limits,
                                               QString*                                      error,
                                               const ProcessorCatalog::Provider::References& factories = {})
    {
        try
        {
            if (error)
            {
                error->clear();
            }
            if (limits.maxBytes <= 0 || limits.maxChunks <= 0 || limits.maxDepth <= 0 || limits.maxInstances <= 0
                || limits.eventBudget <= 0)
            {
                throw std::invalid_argument("Processing node limits must be positive");
            }
            if (plan->_children.size() != factories.size())
            {
                throw std::invalid_argument("Declared children require a prepared registry");
            }
            const auto overrides = config.value("children").toMap();
            auto       values    = plan->_type.defaults;
            for (auto it = config.cbegin(); it != config.cend(); ++it)
            {
                if (it.key() == "children" && !plan->_children.isEmpty())
                {
                    if (it.value().typeId() != QMetaType::QVariantMap)
                    {
                        plan->_invalid(it.key(), "expected child configuration map");
                    }
                    for (auto child = overrides.cbegin(); child != overrides.cend(); ++child)
                    {
                        if (!plan->_children.contains(child.key()) || child.value().typeId() != QMetaType::QVariantMap)
                        {
                            plan->_invalid(child.key(), "invalid child override");
                        }
                    }
                    values.insert(it.key(), it.value());
                    continue;
                }
                if (!plan->_configure && !values.contains(it.key()))
                {
                    plan->_invalid(it.key(), "unknown property");
                }
                values.insert(it.key(), it.value());
            }
            const auto setters = plan->_properties.prepare(values, limits.directory);
            auto       result  = std::unique_ptr<Runtime>(new Runtime(std::move(plan), std::move(values), limits));
            for (const auto& set : setters)
            {
                set(result->_instance);
            }
            if (result->_plan->_configure)
            {
                result->_plan->_configure(result->_instance, result->_config, limits);
            }
            result->_instance._context._configuring = false;
            for (auto it = factories.cbegin(); it != factories.cend(); ++it)
            {
                const auto member = result->_plan->_children.value(it.key());
                if (!member)
                {
                    throw std::invalid_argument("Missing child binding");
                }
                auto child = it.value()(overrides.value(it.key()).toMap(), limits, error);
                if (!child)
                {
                    return {};
                }
                auto& node = result->_instance.*member;
                node.bind(std::move(child), limits, [self = result.get(), alias = it.key()](QString reason) {
                    if (!self->_closed)
                    {
                        self->publishError(alias + ": " + reason);
                    }
                });
                result->_children.append(&node);
            }
            return result;
        }
        catch (...)
        {
            if (error)
            {
                *error = _exception();
            }
            return {};
        }
    }

    QVariantMap configuration() const override
    {
        return _config;
    }
    QString diagnostics() const override
    {
        return _instance._context._diagnostics;
    }

    int inputCount() const override
    {
        return _plan->_type.inputCount;
    }
    int outputCount() const override
    {
        return _plan->_type.outputCount;
    }
    QString inputName(int port) const override
    {
        return _plan->_type.inputNames.value(port);
    }
    QString outputName(int port) const override
    {
        return _plan->_type.outputNames.value(port);
    }

    void activate(std::function<void(QString)> ready) override
    {
        if (_closed || _started)
        {
            ready(QString("Processor already started or closed"));
            return;
        }

        _started  = true;
        _starting = true;
        _activateChild(0, std::move(ready));
    }

    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        if (QThread::currentThread() != thread() || _closed || !_failure.isEmpty() || input.port < 0
            || input.port >= inputCount() || input.bytes.size() > _instance._context._inputLimit)
        {
            return AcceptResult::Rejected;
        }
        if (!_ready || _starting || _publishing || _busy[input.port])
        {
            return AcceptResult::WouldBlock;
        }

        if (!callbacks.completed)
        {
            return AcceptResult::Rejected;
        }

        const int   port    = input.port;
        const auto& binding = _plan->_inputs[port];
        _busy[port]         = true;
        Invocation call {
            {++_request, port, input.bytes}
        };
        _routes[port] = {std::move(callbacks), _request};
        if (binding.async)
        {
            retainPacketBytes(call.packet.data, "lineflow.input");
            auto task = _process(port, call.packet.data);
            _schedule({Kind::Input, std::move(call), {}, std::move(task)});
            return AcceptResult::Accepted;
        }

        ++_depth;
        QPointer<Runtime> guard(this);
        auto*             outer = _enter(&call);
        QString           error;
        try
        {
            _returned(call, binding.invoke(_instance, std::move(input.bytes)));
        }
        catch (...)
        {
            error = _exception();
        }
        if (guard)
        {
            _enter(outer);
            _complete(call, std::move(error));
        }
        if (guard)
        {
            --_depth;
            _acknowledge();
        }
        return AcceptResult::Accepted;
    }

    void cancel(std::function<void()> quiescent) override
    {
        _close();
        if (quiescent)
        {
            _pending.append(std::move(quiescent));
        }
        _acknowledge();
    }

private:
    Plan                         _plan;
    QString                      _failure;
    QVariantMap                  _config;
    Limits                       _limits;
    std::array<bool, 2>          _busy {};
    Invocation*                  _current    = nullptr;
    bool                         _publishing = false;
    bool                         _closed     = false;
    QList<std::function<void()>> _pending;
    bool                         _started  = false;
    bool                         _starting = false;
    bool                         _stopping = false;
    bool                         _stopped  = false;
    bool                         _ready    = !requires(T& node) { node.start(); };
    T                            _instance;

    quint64                _request = 0;
    quint64                _nextJob = 0;
    int                    _depth   = 0;
    std::map<quint64, Job> _jobs;
    qsizetype              _background = 0;

    std::array<Route, 2> _routes;
    OutputQueue          _queue;
    detail::Producers    _producers;
    QList<Node*>         _children;
    bool                 _childrenClosing = false;
    int                  _retiring        = 0;

    Runtime(Plan plan, QVariantMap config, Limits limits) :
        _plan(std::move(plan)), _config(std::move(config)), _limits(std::move(limits)),
        _queue(_limits,
               [this](const Chunk& packet, std::function<void()> wake) {
                   const bool exclusive = _plan->_outputs.at(packet.port).independent;
                   if (exclusive)
                   {
                       _publishing = true;
                   }
                   const auto restore = qScopeGuard([guard = QPointer<Runtime>(this), exclusive] {
                       if (guard && exclusive)
                       {
                           guard->_publishing = false;
                       }
                   });
                   return admitOutput(packet, std::move(wake));
               }),
        _producers(
            this,
            _limits,
            [this](QString reason) {
                _instance._context.log(reason);
                publishError(std::move(reason));
            },
            [this] { _acknowledge(); })
    {
        if (!_plan->_children.isEmpty())
        {
            _ready = false;
        }
        _instance._context._inputLimit = _limits.maxBytes;
        _instance._context._fail       = [this](QString reason) {
            _failure = reason;
            publishError(std::move(reason));
        };
        _instance._context._clock     = _plan->_clock.get();
        _instance._context._origin    = _plan->_clock ? _plan->_clock->milliseconds() : 0;
        _instance._context._producers = &_producers;
        _instance._context._submit    = [this](Task<void> task) {
            if (_closed || QThread::currentThread() != thread())
            {
                throw std::logic_error("Cannot schedule work outside the live owner thread");
            }
            if (_background >= _limits.maxChunks || _depth >= _limits.maxDepth)
            {
                throw std::length_error("Lineflow task limit exceeded");
            }
            ++_background;
            _schedule({Kind::Background, {}, {}, std::move(task)});
        };

        for (int i = 0; i < outputCount(); ++i)
        {
            auto& output = _instance.*(_plan->_outputs[i].target);
            output._send = [this, i, owner = thread()](const QByteArray& data) {
                if (QThread::currentThread() != owner)
                {
                    return _independent(i, data);
                }
                if (_closed || (!_ready && !_starting))
                {
                    return SendResult(SendStatus::Closed);
                }
                if (!_current || _plan->_outputs[i].independent)
                {
                    return _independent(i, data);
                }
                _current->sent = true;
                _charge(*_current, data.size());
                auto result   = _deliver(*_current, i, data);
                result._valid = [guard = QPointer<Runtime>(this), request = _current->packet.request] {
                    return guard && !guard->_closed && guard->_current && guard->_current->packet.request == request;
                };
                return result;
            };
        }
    }

    static QString _exception()
    {
        try
        {
            throw;
        }
        catch (const std::exception& e)
        {
            return QString::fromUtf8(e.what()).left(1024);
        }
        catch (...)
        {
            return QString("Unknown Lineflow node failure");
        }
    }

    void _charge(Invocation& call, qsizetype size) const
    {
        if (call.packets >= std::min(_limits.maxSteps, std::max(_limits.maxChunks, _limits.maxBytes))
            || size > _limits.maxBytes - call.bytes)
        {
            throw std::length_error("Lineflow output limit exceeded");
        }
        ++call.packets;
        call.bytes += size;
    }

    SendResult _independent(int port, const QByteArray& data)
    {
        return _queue.send({data, port}, {}, [this](QString reason) {
            if (!_closed && !reason.isEmpty())
            {
                publishError(std::move(reason));
            }
        });
    }

    SendResult _deliver(Invocation& call, int port, const QByteArray& data)
    {
        auto&      route   = _routes[call.packet.port];
        const auto request = route.request;
        auto       sink    = [this, &route, request](const Chunk& chunk, std::function<void()> wake) {
            if (_closed || route.request != request)
            {
                return Admission::Closed;
            }
            if (route.callbacks.admit)
            {
                return route.callbacks.admit(chunk, std::move(wake));
            }
            if (route.callbacks.output)
            {
                auto output = route.callbacks.output;
                output(chunk);
            }
            return Admission::Accepted;
        };
        auto done = [this, &route, request, input = call.packet.port](QString error) {
            if (_closed || route.request != request)
            {
                return;
            }
            if (!error.isEmpty())
            {
                route.error = std::move(error);
            }
            --route.pending;
            _finish(input);
        };
        auto inserted = [&route, request] {
            if (route.request == request)
            {
                ++route.pending;
            }
        };
        return _queue.send({data, port}, std::move(sink), std::move(done), std::move(inserted));
    }

    void _finish(int port)
    {
        auto& route = _routes[port];
        if (!route.finished || route.pending || _closed)
        {
            return;
        }
        ++_depth;
        QPointer<Runtime> guard(this);
        auto              completed = std::move(route.callbacks.completed);
        auto              error     = std::move(route.error);
        if (_plan->_failStop)
        {
            if (_failure.isEmpty())
            {
                _failure = error;
            }
            error = _failure;
        }
        route       = {};
        _busy[port] = false;
        completed(std::move(error));
        if (!guard)
        {
            return;
        }
        --_depth;
        _acknowledge();
    }

    Invocation* _enter(Invocation* call)
    {
        _instance._context._packet = call ? &call->packet : nullptr;
        return std::exchange(_current, call);
    }

    void _activateChild(qsizetype index, std::function<void(QString)> ready)
    {
        if (index < _children.size())
        {
            _children[index]->activate([this, index, ready = std::move(ready)](QString error) mutable {
                if (_closed)
                {
                    return;
                }
                if (!error.isEmpty())
                {
                    _startedHook(std::move(ready), std::move(error));
                }
                else
                {
                    _activateChild(index + 1, std::move(ready));
                }
            });
            return;
        }
        if (index == _children.size() && _instance._context._activate)
        {
            _instance._context._activate(
                [guard = QPointer<Runtime>(this), index, ready = std::move(ready)](QString error) mutable {
                    if (!guard || guard->_closed || !guard->_starting)
                    {
                        return;
                    }
                    if (!error.isEmpty())
                    {
                        guard->_startedHook(std::move(ready), std::move(error));
                        return;
                    }
                    guard->_activateChild(index + 1, std::move(ready));
                });
            return;
        }
        ++_depth;
        QString error;
        try
        {
            if constexpr (requires(T& node) { node.start(); })
            {
                if constexpr (std::same_as<decltype(_instance.start()), Task<void>>)
                {
                    auto task = _instance.start();
                    --_depth;
                    _schedule({Kind::Start, {}, std::move(ready), std::move(task)});
                    return;
                }
                else
                {
                    _instance.start();
                }
            }
        }
        catch (...)
        {
            error = _exception();
        }
        _startedHook(std::move(ready), std::move(error));
        --_depth;
        _acknowledge();
    }

    void _startedHook(std::function<void(QString)> ready, QString error)
    {
        _starting = false;
        if (_closed)
        {
            return;
        }
        if (!error.isEmpty())
        {
            _close();
        }
        _ready = !_closed;
        if (_ready)
        {
            _producers.activate();
        }
        if (ready)
        {
            ready(std::move(error));
        }
    }

    void _returned(Invocation& call, const QList<QByteArray>& packets)
    {
        if (call.sent && !packets.isEmpty())
        {
            throw std::logic_error("Cannot return packets after explicit output");
        }
        if (packets.size() > _limits.maxChunks)
        {
            throw std::length_error("Lineflow returned batch exceeds packet limit");
        }
        for (const auto& packet : packets)
        {
            _charge(call, packet.size());
        }
        const int output = _plan->_inputs[call.packet.port].returnIndex;
        for (const auto& packet : packets)
        {
            QPointer<Runtime> guard(this);
            // A plain sink accepts synchronously, including reentry from the opposite port.
            auto& callbacks = _routes[call.packet.port].callbacks;
            if (!callbacks.admit && !_plan->_inputs[call.packet.port].async)
            {
                auto send = callbacks.output;
                if (send)
                {
                    auto bytes = packet;
                    retainPacketBytes(bytes, "lineflow.return");
                    send({std::move(bytes), output});
                }
                if (!guard || _closed || !_failure.isEmpty())
                {
                    return;
                }
                continue;
            }
            auto result = _deliver(call, output, packet);
            if (!guard || _closed)
            {
                return;
            }
            if (result.status() == SendStatus::WouldBlock)
            {
                auto& route = _routes[call.packet.port];
                ++route.pending;
                result.wait([this, &route, port = call.packet.port](SendStatus) {
                    if (_closed)
                    {
                        return;
                    }
                    --route.pending;
                    _finish(port);
                });
            }
        }
    }

    void _complete(Invocation& call, QString error)
    {
        auto& route    = _routes[call.packet.port];
        route.finished = true;
        if (!error.isEmpty())
        {
            route.error = std::move(error);
        }
        _finish(call.packet.port);
    }

    Task<void> _process(int port, QByteArray bytes)
    {
        auto packets = co_await _plan->_inputs[port].async(_instance, std::move(bytes));
        _returned(*_current, packets);
    }

    void _schedule(Job job)
    {
        const auto id           = ++_nextJob;
        auto&      entry        = _jobs.emplace(id, std::move(job)).first->second;
        auto       handle       = entry.task.handle();
        handle.promise().clock  = _plan->_clock.get();
        handle.promise().owner  = this;
        handle.promise().resume = [this, id](std::coroutine_handle<> next) { _resume(id, next); };
        _resume(id, handle);
    }

    void _resume(quint64 id, std::coroutine_handle<> next)
    {
        auto it = _jobs.find(id);
        if (it == _jobs.end())
        {
            return;
        }
        auto& job = it->second;
        ++_depth;
        auto* outer = _enter(job.kind == Kind::Input ? &job.call : nullptr);
        // The output callback may destroy this runtime. Leave the coroutine frame before delivery.
        QPointer<Runtime> guard(this);
        _queue.beginResume();
        next.resume();
        _enter(outer);
        _queue.endResume();
        if (!guard)
        {
            return;
        }
        if (job.task.handle().done())
        {
            QString error;
            try
            {
                job.task.result();
            }
            catch (...)
            {
                error = _exception();
            }
            if (job.kind == Kind::Input)
            {
                _complete(job.call, std::move(error));
            }
            else if (job.kind == Kind::Background)
            {
                --_background;
                if (!error.isEmpty())
                {
                    _instance._context.log(error);
                }
            }
            else if (job.kind == Kind::Start)
            {
                _startedHook(std::move(job.ready), std::move(error));
            }
            else
            {
                _stopping = false;
                _stopped  = true;
                if (!error.isEmpty())
                {
                    publishError(std::move(error));
                }
            }
            if (!guard)
            {
                return;
            }
            _jobs.erase(it);
        }
        --_depth;
        _acknowledge();
    }

    void _close()
    {
        _closed                       = true;
        _instance._context._cancelled = true;
        _queue.close();
        _producers.close();
    }

    void _acknowledge()
    {
        if (!_closed || _depth || _stopping)
        {
            return;
        }
        _jobs.clear();
        if (!_childrenClosing)
        {
            _childrenClosing = true;
            _retiring        = int(_children.size());
            ++_depth;
            if (_instance._context._cancel)
            {
                ++_retiring;
                _instance._context._cancel([guard = QPointer<Runtime>(this)] {
                    if (guard)
                    {
                        --guard->_retiring;
                        guard->_acknowledge();
                    }
                });
            }
            for (auto* child : _children)
            {
                child->cancel([this] {
                    --_retiring;
                    _acknowledge();
                });
            }
            --_depth;
        }
        if (_retiring || !_producers.drained())
        {
            return;
        }
        if (!_stopped && _started)
        {
            _stopping = true;
            try
            {
                if constexpr (requires(T& node) { node.stop(); })
                {
                    if constexpr (std::same_as<decltype(_instance.stop()), Task<void>>)
                    {
                        _schedule({Kind::Stop, {}, {}, _instance.stop()});
                        return;
                    }
                    else
                    {
                        _instance.stop();
                    }
                }
            }
            catch (...)
            {
                publishError(_exception());
            }
            _stopping = false;
            _stopped  = true;
        }

        const auto pending = std::exchange(_pending, {});
        for (const auto& done : pending)
        {
            done();
        }
    }
};
} // namespace termaster::lineflow
