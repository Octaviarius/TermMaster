#pragma once

#include <QThread>
#include <Termaster/Core/Processing/Lineflow/Task.h>
#include <Termaster/Core/Processing/Processor.h>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace termaster::lineflow
{
/** Owner-thread declared child. Cancellation retains the backend until quiescent. */
class Node
{
public:
    Node() = default;
    Q_DISABLE_COPY_MOVE(Node)
    ~Node()
    {
        if (_state && !_state->closed)
        {
            cancel({});
        }
    }

    void bind(std::unique_ptr<::Processor> processor,
              const ::Processor::Limits&   limits,
              std::function<void(QString)> failure)
    {
        if (_state || !processor || processor->thread() != QThread::currentThread() || processor->inputCount() < 1
            || processor->inputCount() > 32 || limits.maxBytes < 0 || limits.maxChunks < 1)
        {
            throw std::invalid_argument("Invalid declared child binding");
        }
        auto state       = std::make_shared<State>();
        state->processor = std::move(processor);
        state->limits    = limits;
        state->failure   = std::move(failure);
        state->calls.resize(size_t(state->processor->inputCount()));
        _state                          = state;
        const std::weak_ptr<State> weak = state;
        state->processor->setOutputHandler([weak](::Processor::Chunk) {
            if (auto owner = weak.lock(); owner && !owner->closed && owner->failure)
            {
                owner->failure(QStringLiteral("Independent declared child traffic is unsupported"));
            }
        });
        state->processor->setAdmissionHandler([weak](const ::Processor::Chunk&, std::function<void()>) {
            if (auto owner = weak.lock(); owner && !owner->closed && owner->failure)
            {
                owner->failure(QStringLiteral("Independent declared child traffic is unsupported"));
            }
            return ::Processor::Admission::Closed;
        });
        state->processor->setErrorHandler([weak](QString error) {
            if (auto owner = weak.lock(); owner && !owner->closed && owner->failure)
            {
                owner->failure(std::move(error));
            }
        });
    }

    void activate(std::function<void(QString)> ready)
    {
        auto state = _owner();
        if (state->closed || state->started)
        {
            ready(QStringLiteral("Declared child already activated or closed"));
            return;
        }
        state->started = true;
        state->processor->activate([state, ready = std::move(ready)](QString error) mutable {
            state->ready = error.isEmpty() && !state->closed;
            if (state->closed && error.isEmpty())
            {
                error = QStringLiteral("Declared child closed");
            }
            ready(std::move(error));
        });
    }

    void cancel(std::function<void()> done)
    {
        if (!_state)
        {
            if (done)
            {
                done();
            }
            return;
        }
        auto state = _owner();
        if (state->quiescent)
        {
            if (done)
            {
                done();
            }
            return;
        }
        if (done)
        {
            state->cancelled.push_back(std::move(done));
        }
        if (state->closed)
        {
            return;
        }
        state->closed = true;
        state->ready  = false;
        for (auto& weak : state->calls)
        {
            if (auto call = weak.lock())
            {
                call->error = QStringLiteral("Declared child cancelled");
                call->done  = true;
                call->event.set();
            }
        }
        state->processor->cancel([state] {
            state->quiescent = true;
            auto callbacks   = std::exchange(state->cancelled, {});
            for (auto& callback : callbacks)
            {
                callback();
            }
        });
    }

    Task<QList<QByteArray>> process(QByteArray data, int port = 0)
    {
        const auto        packets = co_await processWithPorts(std::move(data), port);
        QList<QByteArray> values;
        for (const auto& packet : packets)
        {
            values.append(packet.bytes);
        }
        co_return values;
    }

    Task<QList<::Processor::Chunk>> processWithPorts(QByteArray data, int port = 0)
    {
        auto state = _owner();
        if (state->closed || !state->ready || port < 0 || size_t(port) >= state->calls.size()
            || data.size() > state->limits.maxBytes)
        {
            throw std::invalid_argument("Declared child is unavailable or input is invalid");
        }
        if (!state->calls[size_t(port)].expired())
        {
            throw std::logic_error("Declared child input already active");
        }
        auto call                       = std::make_shared<Call>();
        state->calls[size_t(port)]      = call;
        const std::weak_ptr<State> weak = state;
        ::Processor::Callbacks     callbacks;
        callbacks.output = [state, call](::Processor::Chunk packet) { _append(state, call, packet); };
        callbacks.admit  = [weak, call](const ::Processor::Chunk& packet, std::function<void()>) {
            auto state = weak.lock();
            return state && _append(state, call, packet) ? ::Processor::Admission::Accepted :
                                                           ::Processor::Admission::Closed;
        };
        callbacks.completed = [weak, call, port](QString error) {
            if (call->done)
            {
                return;
            }
            if (call->error.isEmpty())
            {
                call->error = std::move(error);
            }
            call->done = true;
            if (auto state = weak.lock())
            {
                state->calls[size_t(port)].reset();
            }
            call->event.set();
        };
        const auto accepted = state->processor->accept({QByteArray(data.constData(), data.size()), port},
                                                       std::move(callbacks));
        if (accepted != ::Processor::AcceptResult::Accepted)
        {
            state->calls[size_t(port)].reset();
            throw std::runtime_error("Declared child rejected or blocked input");
        }
        try
        {
            co_await waitFor(call->event.wait(), std::chrono::seconds(5));
        }
        catch (const Timeout&)
        {
            cancel({});
            throw;
        }
        if (!call->error.isEmpty())
        {
            throw std::runtime_error(call->error.toStdString());
        }
        co_return std::move(call->packets);
    }

private:
    struct Call
    {
        Event                     event;
        QList<::Processor::Chunk> packets;
        QString                   error;
        qsizetype                 bytes = 0;
        bool                      done  = false;
    };
    struct State
    {
        std::unique_ptr<::Processor>       processor;
        ::Processor::Limits                limits;
        std::function<void(QString)>       failure;
        std::vector<std::weak_ptr<Call>>   calls;
        std::vector<std::function<void()>> cancelled;
        bool                               started   = false;
        bool                               ready     = false;
        bool                               closed    = false;
        bool                               quiescent = false;
    };
    std::shared_ptr<State> _state;

    std::shared_ptr<State> _owner() const
    {
        if (!_state || _state->processor->thread() != QThread::currentThread())
        {
            throw std::logic_error("Declared child requires its owner thread");
        }
        return _state;
    }
    static bool _append(const std::shared_ptr<State>& state,
                        const std::shared_ptr<Call>&  call,
                        const ::Processor::Chunk&     packet)
    {
        if (state->closed || call->done)
        {
            return false;
        }
        if (packet.port < 0 || packet.port >= state->processor->outputCount()
            || call->packets.size() >= state->limits.maxChunks
            || packet.bytes.size() > state->limits.maxBytes - call->bytes)
        {
            call->error = QStringLiteral("Declared child output exceeds bounds or has invalid port");
            return false;
        }
        call->bytes += packet.bytes.size();
        call->packets.append({QByteArray(packet.bytes.constData(), packet.bytes.size()), packet.port});
        return true;
    }
};
} // namespace termaster::lineflow
