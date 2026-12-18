#include "../Threading/ThreadJoinGuard.h"

#include <QCoreApplication>
#include <QEvent>
#include <QEventLoop>
#include <QLoggingCategory>
#include <QPointer>
#include <QSemaphore>
#include <QThread>
#include <QTimer>
#include <Termaster/Core/Processing/PacketStorage.h>
#include <Termaster/Core/Processing/ThreadedProcessor.h>
#include <algorithm>
#include <atomic>
#include <deque>
#include <exception>
#include <map>
#include <mutex>
#include <set>

namespace
{
Q_LOGGING_CATEGORY(workerLog, "termaster.processing.worker")
Q_LOGGING_CATEGORY(workerTrace, "termaster.processing.worker.trace", QtInfoMsg)
} // namespace

struct ThreadedProcessor::State : std::enable_shared_from_this<State>
{
    struct Event
    {
        enum class Kind
        {
            Output,
            Completed,
            Error
        };
        Kind    kind;
        quint64 id = 0;
        Chunk   output;
        QString error;
    };
    struct Input
    {
        quint64 id;
        Chunk   chunk;
    };

    std::shared_ptr<const ProcessorRegistry::Prepared>       prepared;
    std::shared_ptr<const void>                              execution;
    QVariantMap                                              overrides;
    Limits                                                   limits;
    QVariantMap                                              configuration;
    QStringList                                              inputNames;
    QStringList                                              outputNames;
    ThreadJoinGuard                                          nativeJoin;
    QSemaphore                                               started;
    QString                                                  startupError;
    QObject*                                                 ownerContext  = nullptr;
    QObject*                                                 workerContext = nullptr;
    QThread*                                                 worker        = nullptr;
    QPointer<ThreadedProcessor>                              facade; // Accessed only by the facade thread.
    std::atomic<bool>                                        stopping = false;
    std::mutex                                               contextMutex;
    std::mutex                                               eventsMutex;
    std::deque<Event>                                        events;
    qsizetype                                                eventBytes     = 0;
    qsizetype                                                eventChunks    = 0;
    bool                                                     deliveryQueued = false;
    bool                                                     overflowed     = false;
    std::map<std::pair<quint64, int>, std::function<void()>> admissionWaiters;
    std::map<int, quint64>                                   blocked;
    quint64                                                  nextAttempt = 0;
    bool                                                     draining    = false;

    // The following state belongs exclusively to the worker thread.
    std::shared_ptr<Processor> processor;
    std::deque<Input>          inputs;
    QEventLoop*                loop = nullptr;
    QString                    directory;
    bool                       cancellationStarted = false;
    bool                       cleaned             = false;
    bool                       retryQueued         = false;
    bool                       startupFinished     = false;

    bool enqueue(std::function<void()> operation)
    {
        const std::lock_guard lock(contextMutex);
        return workerContext && QMetaObject::invokeMethod(workerContext, std::move(operation), Qt::QueuedConnection);
    }

    void finishStartup(QString error)
    {
        if (startupFinished)
        {
            return;
        }
        startupFinished = true;
        startupError    = QString(error.constData(), error.size());
        if (stopping && startupError.isEmpty())
        {
            startupError = QString::fromLatin1("Processor worker startup was cancelled");
        }
        started.release();
        if (!startupError.isEmpty() || stopping)
        {
            stopWorker();
        }
    }

    void start()
    {
        qCDebug(workerTrace) << "Processor worker started";
        try
        {
            const bool retained = nativeJoin.captureCurrentThread(&startupError);
            if (!stopping && retained)
            {
                processor = prepared->instantiate(overrides, &startupError, directory);
                if (processor)
                {
                    configuration = processor->configuration();
                    auto self     = shared_from_this();
                    processor->setOutputHandler(
                        [self](Chunk output) { self->post({Event::Kind::Output, 0, std::move(output), {}}); });
                    processor->setAdmissionHandler([self](const Chunk& output, std::function<void()> wake) {
                        return self->admit(0, output, std::move(wake));
                    });
                    processor->setErrorHandler([self](QString error) {
                        if (!self->startupFinished)
                        {
                            self->finishStartup(std::move(error));
                            return;
                        }
                        self->post({Event::Kind::Error, 0, {}, std::move(error)});
                        self->stopWorker();
                    });
                    const std::weak_ptr<State> weak = self;
                    processor->activate([weak](QString error) {
                        if (auto state = weak.lock(); state && !state->cleaned && !state->cancellationStarted)
                        {
                            state->finishStartup(std::move(error));
                        }
                    });
                    return;
                }
            }
        }
        catch (const std::exception& exception)
        {
            startupError = QString::fromLatin1("Processor worker startup failed: ")
                         + QString::fromUtf8(exception.what());
        }
        catch (...)
        {
            startupError = QString::fromLatin1("Processor worker startup failed with an unknown exception");
        }
        if (!processor && startupError.isEmpty())
        {
            startupError = QString::fromLatin1("Processor worker startup was cancelled");
        }
        finishStartup(startupError);
    }

    Admission admit(quint64 id, const Chunk& output, std::function<void()> wake)
    {
        {
            const std::lock_guard lock(eventsMutex);
            if (stopping || overflowed || output.port < 0 || output.port >= outputNames.size()
                || output.bytes.size() > limits.maxBytes)
            {
                return Admission::Closed;
            }
            if (eventChunks >= limits.maxChunks || output.bytes.size() > limits.maxBytes - eventBytes
                || events.size() >= size_t(limits.maxChunks) + size_t(inputNames.size()))
            {
                admissionWaiters[{id, output.port}] = std::move(wake);
                return Admission::WouldBlock;
            }
        }
        // Admission and publication run exclusively on the worker; only the owner removes events.
        post({Event::Kind::Output, id, output, {}});
        return Admission::Accepted;
    }

    void wakeAdmissions()
    {
        std::map<std::pair<quint64, int>, std::function<void()>> callbacks;
        {
            const std::lock_guard lock(eventsMutex);
            callbacks.swap(admissionWaiters);
        }
        if (!callbacks.empty())
        {
            auto self = shared_from_this();
            enqueue([self, callbacks = std::move(callbacks)]() mutable {
                for (auto& entry : callbacks)
                {
                    if (!self->stopping && entry.second)
                    {
                        entry.second();
                    }
                }
            });
        }
    }

    void post(Event event)
    {
        if (stopping)
        {
            return;
        }
        bool enqueueDelivery = false;
        bool overflow        = false;
        {
            const std::lock_guard lock(eventsMutex);
            if (overflowed)
            {
                return;
            }
            const bool full = events.size() >= size_t(limits.maxChunks) + size_t(inputNames.size());
            if (full
                || (event.kind == Event::Kind::Output
                    && (event.output.port < 0 || event.output.port >= outputNames.size()
                        || event.output.bytes.size() > limits.maxBytes - eventBytes
                        || eventChunks >= limits.maxChunks)))
            {
                qCWarning(workerLog) << "Processor output delivery exceeded configured queue limits";
                overflowed = true;
                overflow   = true;
                events.clear();
                eventBytes  = 0;
                eventChunks = 0;
                event       = {Event::Kind::Error,
                               0,
                               {},
                               QString::fromLatin1("Processor worker output queue limit exceeded")};
            }
            if (event.kind == Event::Kind::Output)
            {
                eventBytes += event.output.bytes.size();
                ++eventChunks;
                retainPacketBytes(event.output.bytes, "worker.out");
            }
            event.error = QString(event.error.constData(), std::min<qsizetype>(event.error.size(), 4096));
            events.push_back(std::move(event));
            enqueueDelivery = !deliveryQueued;
            deliveryQueued  = true;
        }
        if (enqueueDelivery)
        {
            auto self = shared_from_this();
            QMetaObject::invokeMethod(
                ownerContext,
                [self] {
                    if (self->facade)
                    {
                        self->facade->_drain();
                    }
                },
                Qt::QueuedConnection);
        }
        if (overflow)
        {
            stopWorker();
        }
    }

    void pump()
    {
        if (stopping || cancellationStarted)
        {
            stopWorker();
            return;
        }
        const auto count = inputs.size();
        for (size_t index = 0; index < count && !inputs.empty(); ++index)
        {
            auto input = std::move(inputs.front());
            inputs.pop_front();
            const auto   id     = input.id;
            auto         self   = shared_from_this();
            AcceptResult result = AcceptResult::Rejected;
            try
            {
                result = processor->accept(input.chunk,
                                           {[self, id](Chunk output) {
                                                self->post({Event::Kind::Output, id, std::move(output), {}});
                                            },
                                            [self, id](QString error) {
                                                self->post({Event::Kind::Completed, id, {}, std::move(error)});
                                            },
                                            [self, id](const Chunk& output, std::function<void()> wake) {
                                                return self->admit(id, output, std::move(wake));
                                            }});
            }
            catch (const std::exception& exception)
            {
                post({Event::Kind::Error,
                      0,
                      {},
                      QString::fromLatin1("Processor execution failed: ") + QString::fromUtf8(exception.what())});
                stopWorker();
                return;
            }
            catch (...)
            {
                post({Event::Kind::Error,
                      0,
                      {},
                      QString::fromLatin1("Processor execution failed with an unknown exception")});
                stopWorker();
                return;
            }
            if (result == AcceptResult::WouldBlock)
            {
                inputs.push_back(std::move(input));
            }
            else if (result == AcceptResult::Rejected)
            {
                post({Event::Kind::Completed, id, {}, QString::fromLatin1("Processor rejected an admitted packet")});
            }
            if (stopping || cancellationStarted)
            {
                break;
            }
        }
        if (!inputs.empty() && !cancellationStarted && !retryQueued)
        {
            retryQueued = true;
            auto self   = shared_from_this();
            QTimer::singleShot(1, workerContext, [self] {
                self->retryQueued = false;
                self->pump();
            });
        }
    }

    void stopWorker()
    {
        if (cancellationStarted)
        {
            return;
        }
        qCDebug(workerTrace) << "Processor worker cancellation requested";
        cancellationStarted = true;
        if (!startupFinished)
        {
            startupFinished = true;
            if (startupError.isEmpty())
            {
                startupError = QString::fromLatin1("Processor activation was cancelled");
            }
            started.release();
        }
        inputs.clear();
        auto self    = shared_from_this();
        auto release = [self] {
            // Leave the acknowledgement's stack before releasing a provider tree.
            QMetaObject::invokeMethod(self->workerContext, [self] { self->cleanup(); }, Qt::QueuedConnection);
        };
        if (processor)
        {
            processor->setOutputHandler({});
            processor->setErrorHandler({});
            try
            {
                processor->cancel(std::move(release));
            }
            catch (...)
            {
                qCCritical(workerLog) << "Processor cancellation threw; worker and provider remain pinned";
            }
        }
        else
        {
            release();
        }
    }

    void cleanup()
    {
        if (cleaned)
        {
            return;
        }
        processor.reset();
        // Composite retirement may release more native children. Keep the event loop
        // and provider pins alive until every native object on this private thread died.
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (prepared->activeInstancesOnCurrentThread() != 0)
        {
            auto self = shared_from_this();
            QTimer::singleShot(1, workerContext, [self] { self->cleanup(); });
            return;
        }
        cleaned = true;
        qCDebug(workerTrace) << "Processor worker tree destroyed";
        if (loop)
        {
            loop->quit();
        }
    }
};

ThreadedProcessor::ThreadedProcessor(std::shared_ptr<State> state) :
    _state(std::move(state)), _pending(size_t(_state->inputNames.size()))
{
}

ThreadedProcessor::~ThreadedProcessor()
{
    cancel({});
    _state->facade = nullptr;
}

std::shared_ptr<Processor> ThreadedProcessor::create(std::shared_ptr<const ProcessorRegistry::Prepared> prepared,
                                                     const QVariantMap&                                 overrides,
                                                     QString*                                           error,
                                                     const QString&                                     directory)
{
    if (error)
    {
        error->clear();
    }
    if (!prepared)
    {
        if (error)
        {
            *error = QString::fromLatin1("Processor preparation is missing");
        }
        return {};
    }
    auto state       = std::make_shared<State>();
    state->execution = prepared->retainExecution(error);
    if (!state->execution)
    {
        return {};
    }
    state->limits        = prepared->limits();
    state->inputNames    = prepared->inputNames();
    state->outputNames   = prepared->outputNames();
    state->prepared      = std::move(prepared);
    state->overrides     = overrides;
    state->directory     = directory;
    state->ownerContext  = new QObject;
    state->workerContext = new QObject;
    auto facade          = std::shared_ptr<ThreadedProcessor>(new ThreadedProcessor(state));
    state->facade        = facade.get();
    state->worker        = QThread::create([state] {
        state->start();
        QEventLoop loop;
        state->loop = &loop;
        if (!state->cleaned)
        {
            loop.exec();
        }
        state->loop = nullptr;
        const std::lock_guard lock(state->contextMutex);
        delete state->workerContext;
        state->workerContext = nullptr;
    });
    state->workerContext->moveToThread(state->worker);
    QObject::connect(state->worker, &QThread::finished, state->ownerContext, [state] {
        // finished precedes thread-local destruction. Join before releasing provider code
        // or the registry shutdown reservation, then acknowledge owner-thread quiescence.
        QString error;
        if (!state->worker->wait() || !state->nativeJoin.waitAndClose(&error))
        {
            qCCritical(workerLog) << "Processor worker join failed; provider remains pinned" << error;
            return;
        }
        state->prepared.reset();
        state->execution.reset();
        if (state->facade)
        {
            state->facade->_finish();
        }
        state->ownerContext->deleteLater();
    });
    QObject::connect(state->worker, &QThread::finished, state->worker, &QObject::deleteLater);
    state->worker->start();
    if (!state->started.tryAcquire(1, 5000))
    {
        if (error)
        {
            *error = QString::fromLatin1("Processor worker startup timed out");
        }
        return {};
    }
    if (!state->startupError.isEmpty())
    {
        if (error)
        {
            *error = state->startupError;
        }
        return {};
    }
    return facade;
}

QVariantMap ThreadedProcessor::configuration() const
{
    return _state->configuration;
}

int ThreadedProcessor::inputCount() const
{
    return int(_state->inputNames.size());
}

int ThreadedProcessor::outputCount() const
{
    return int(_state->outputNames.size());
}

QString ThreadedProcessor::inputName(int port) const
{
    return port >= 0 && port < inputCount() ? _state->inputNames[port] : QString {};
}

QString ThreadedProcessor::outputName(int port) const
{
    return port >= 0 && port < outputCount() ? _state->outputNames[port] : QString {};
}

Processor::AcceptResult ThreadedProcessor::accept(Chunk input, Callbacks callbacks)
{
    if (_stopped || input.port < 0 || input.port >= inputCount() || input.bytes.size() > _state->limits.maxBytes)
    {
        return AcceptResult::Rejected;
    }
    auto& pending = _pending[size_t(input.port)];
    if (pending.id || _pendingChunks >= _state->limits.maxChunks
        || input.bytes.size() > _state->limits.maxBytes - _pendingBytes)
    {
        return AcceptResult::WouldBlock;
    }
    const auto id = ++_nextId;
    pending       = {id, input.bytes.size(), std::move(callbacks)};
    ++_pendingChunks;
    _pendingBytes += input.bytes.size();
    retainPacketBytes(input.bytes, "worker.in");
    auto       state  = _state;
    const bool queued = state->enqueue([state, id, input = std::move(input)]() mutable {
        if (!state->stopping && !state->cancellationStarted)
        {
            state->inputs.push_back({id, std::move(input)});
            state->pump();
        }
    });
    if (!queued)
    {
        _pendingBytes -= pending.bytes;
        --_pendingChunks;
        pending = {};
        return AcceptResult::Rejected;
    }
    return AcceptResult::Accepted;
}

void ThreadedProcessor::cancel(std::function<void()> quiescent)
{
    if (_finished)
    {
        if (quiescent)
        {
            quiescent();
        }
        return;
    }
    if (quiescent)
    {
        _quiescent.push_back(std::move(quiescent));
    }
    if (_stopped)
    {
        return;
    }
    _stopped         = true;
    _state->stopping = true;
    setOutputHandler({});
    setErrorHandler({});
    for (auto& pending : _pending)
    {
        pending = {};
    }
    {
        const std::lock_guard lock(_state->eventsMutex);
        _state->events.clear();
        _state->admissionWaiters.clear();
        _state->blocked.clear();
        _state->eventBytes  = 0;
        _state->eventChunks = 0;
    }
    auto state = _state;
    state->enqueue([state] { state->stopWorker(); });
}

void ThreadedProcessor::_drain()
{
    auto state = _state;
    if (state->draining || _stopped)
    {
        return;
    }
    state->draining = true;
    QPointer<ThreadedProcessor> guard(this);
    for (int count = 0; guard && !_stopped && count < state->limits.eventBudget; ++count)
    {
        State::Event event;
        {
            const std::lock_guard lock(state->eventsMutex);
            auto                  selected = state->events.end();
            std::set<quint64>     held;
            for (auto it = state->events.begin(); it != state->events.end(); ++it)
            {
                const int key = it->output.port;
                if (it->kind == State::Event::Kind::Error
                    || (it->kind == State::Event::Kind::Completed && !held.contains(it->id))
                    || (it->kind == State::Event::Kind::Output && !state->blocked.contains(key)))
                {
                    selected = it;
                    break;
                }
                held.insert(it->id);
            }
            if (selected == state->events.end())
            {
                state->deliveryQueued = false;
                state->draining       = false;
                return;
            }
            event = *selected;
        }
        if (event.kind == State::Event::Kind::Error)
        {
            state->draining = false;
            _fail(std::move(event.error));
            return;
        }
        auto      it     = std::find_if(_pending.begin(), _pending.end(), [&](const Pending& value) {
            return value.id == event.id && event.id;
        });
        Admission result = Admission::Accepted;
        if (event.kind == State::Event::Kind::Output)
        {
            const int  key      = event.output.port;
            const auto attempt  = ++state->nextAttempt;
            state->blocked[key] = attempt;
            QPointer<QObject> ownerContext(state->ownerContext);
            auto              wake = [state, key, ownerContext, attempt] {
                if (!ownerContext || state->stopping)
                {
                    return;
                }
                QMetaObject::invokeMethod(
                    ownerContext,
                    [state, key, attempt] {
                        auto position = state->blocked.find(key);
                        if (position == state->blocked.end() || position->second != attempt)
                        {
                            return;
                        }
                        state->blocked.erase(position);
                        if (state->facade && !state->stopping)
                        {
                            state->facade->_drain();
                        }
                    },
                    Qt::QueuedConnection);
            };
            if (!event.id)
            {
                result = admitOutput(event.output, wake);
            }
            else if (it != _pending.end())
            {
                auto callbacks = it->callbacks;
                if (callbacks.admit)
                {
                    result = callbacks.admit(event.output, wake);
                }
                else if (callbacks.output)
                {
                    callbacks.output(event.output);
                }
            }
            if (!guard || state->stopping)
            {
                state->draining = false;
                return;
            }
            if (result == Admission::WouldBlock)
            {
                continue;
            }
            state->blocked.erase(key);
            if (result == Admission::Closed)
            {
                state->draining = false;
                _fail(QStringLiteral("Processor output route closed"));
                return;
            }
        }
        {
            const std::lock_guard lock(state->eventsMutex);
            auto selected = std::find_if(state->events.begin(), state->events.end(), [&](const State::Event& value) {
                return value.kind == event.kind && value.id == event.id && value.output.port == event.output.port;
            });
            if (selected != state->events.end())
            {
                state->events.erase(selected);
            }
            if (event.kind == State::Event::Kind::Output)
            {
                state->eventBytes -= event.output.bytes.size();
                --state->eventChunks;
            }
        }
        state->wakeAdmissions();
        if (event.kind == State::Event::Kind::Completed && it != _pending.end())
        {
            auto completed  = std::move(it->callbacks.completed);
            _pendingBytes  -= it->bytes;
            --_pendingChunks;
            *it = {};
            if (completed)
            {
                completed(std::move(event.error));
            }
        }
    }
    state->draining = false;
    if (guard && !_stopped)
    {
        QMetaObject::invokeMethod(
            state->ownerContext,
            [state] {
                if (state->facade)
                {
                    state->facade->_drain();
                }
            },
            Qt::QueuedConnection);
    }
}

void ThreadedProcessor::_finish()
{
    QPointer<ThreadedProcessor> guard(this);
    if (!_stopped)
    {
        // Deliver a queued worker failure before announcing quiescence.
        _drain();
        if (!guard)
        {
            return;
        }
        if (!_stopped)
        {
            _fail(QString::fromLatin1("Processor worker stopped"));
        }
    }
    if (!guard)
    {
        return;
    }
    _finished      = true;
    auto callbacks = std::move(_quiescent);
    for (auto& callback : callbacks)
    {
        callback();
    }
}

void ThreadedProcessor::_fail(QString error)
{
    std::vector<std::function<void(QString)>> callbacks;
    for (auto& pending : _pending)
    {
        if (pending.id && pending.callbacks.completed)
        {
            callbacks.push_back(std::move(pending.callbacks.completed));
        }
    }
    auto handlerGuard = QPointer<ThreadedProcessor>(this);
    if (callbacks.empty())
    {
        publishError(error);
    }
    for (auto& callback : callbacks)
    {
        if (!handlerGuard || _stopped)
        {
            return;
        }
        callback(error);
    }
    if (handlerGuard)
    {
        cancel({});
    }
}
