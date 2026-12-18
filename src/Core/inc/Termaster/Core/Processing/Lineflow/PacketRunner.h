#pragma once

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>
#include <Termaster/Core/Processing/Lineflow/NodeType.h>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <utility>

namespace termaster::lineflow
{
/** Owner-thread packet harness. Requires a QCoreApplication and uses no Core implementation. */
template <class T>
class PacketRunner
{
public:
    explicit PacketRunner(QVariantMap                                    configuration = {},
                          ::Processor::Limits                            limits        = {},
                          QMap<QString, ProcessorCatalog::Type::Factory> children      = {}) :
        _state(std::make_shared<State>())
    {
        if (!QCoreApplication::instance())
        {
            throw std::logic_error("PacketRunner requires QCoreApplication");
        }
        auto state      = _state;
        state->limits   = limits;
        state->capacity = int(std::min<qsizetype>(limits.maxChunks, std::numeric_limits<int>::max()));
        Registry registry(state->clock);
        registry.template add<T>();
        auto    type    = registry.types().first();
        auto    factory = type.bindChildren ? type.bindChildren(children) : type.create;
        QString error;
        state->runtime = factory ? factory(configuration, limits, &error) : nullptr;
        if (!state->runtime)
        {
            state->error(error.isEmpty() ? QString("PacketRunner factory failed") : error);
            state->closed = true;
            return;
        }
        const std::weak_ptr<State> weak = state;
        state->runtime->setOutputHandler([weak](auto chunk) {
            if (auto state = weak.lock(); state && !state->closed)
            {
                if (state->admit(chunk, {}, 0) != ::Processor::Admission::Accepted)
                {
                    state->error("Legacy output exceeded runner capacity");
                }
            }
        });
        state->runtime->setAdmissionHandler([weak](const auto& chunk, auto wake) {
            auto state = weak.lock();
            return state ? state->admit(chunk, std::move(wake), 0) : ::Processor::Admission::Closed;
        });
        state->runtime->setErrorHandler([weak](auto error) {
            if (auto state = weak.lock(); state && !state->closed)
            {
                state->error(error);
            }
        });
        state->runtime->activate([weak](auto error) {
            if (auto state = weak.lock(); state && !state->closed)
            {
                if (error.isEmpty())
                {
                    state->ready = true;
                }
                else
                {
                    state->error(error);
                }
            }
        });
        drain();
    }
    Q_DISABLE_COPY_MOVE(PacketRunner)
    ~PacketRunner()
    {
        close();
    }

    ::Processor::AcceptResult inject(QByteArray data, int port = 0)
    {
        auto state = _state;
        if (state->closed || !state->runtime)
        {
            return ::Processor::AcceptResult::Rejected;
        }
        const auto id = ++state->sequence;
        ++state->pending;
        const std::weak_ptr<State> weak = state;
        ::Processor::Callbacks     callbacks;
        callbacks.output = [weak](auto chunk) {
            if (auto state = weak.lock(); state && !state->closed)
            {
                if (state->admit(chunk, {}, 0) != ::Processor::Admission::Accepted)
                {
                    state->error("Legacy output exceeded runner capacity");
                }
            }
        };
        callbacks.admit = [weak, id](const auto& chunk, auto wake) {
            auto state = weak.lock();
            return state ? state->admit(chunk, std::move(wake), id) : ::Processor::Admission::Closed;
        };
        callbacks.completed = [weak, id](auto error) {
            if (auto state = weak.lock(); state && !state->closed)
            {
                --state->pending;
                if (!error.isEmpty())
                {
                    state->error(error);
                }
                for (auto it = state->wakes.begin(); it != state->wakes.end();)
                {
                    if (it.key().first == id)
                    {
                        it = state->wakes.erase(it);
                    }
                    else
                    {
                        ++it;
                    }
                }
            }
        };
        const auto result = state->runtime->accept({std::move(data), port}, std::move(callbacks));
        if (result != ::Processor::AcceptResult::Accepted)
        {
            --state->pending;
        }
        return result;
    }
    void advance(std::chrono::milliseconds delta)
    {
        _state->clock->advance(delta);
        drain();
    }
    void setCapacity(int packets)
    {
        if (packets < 0 || packets > _state->limits.maxChunks)
        {
            throw std::invalid_argument("Invalid runner capacity");
        }
        _state->capacity = packets;
        _state->wake();
    }
    void drain()
    {
        for (int iteration = 0; iteration < 32; ++iteration)
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents);
        }
    }
    QList<::Processor::Chunk> take()
    {
        auto packets  = std::exchange(_state->packets, {});
        _state->bytes = 0;
        _state->wake();
        return packets;
    }
    bool ready() const
    {
        return _state->ready && !_state->closed;
    }
    int pending() const
    {
        return _state->pending;
    }
    QStringList errors() const
    {
        return _state->errors;
    }
    void close()
    {
        auto state = _state;
        if (state->closed)
        {
            return;
        }
        state->closed  = true;
        state->ready   = false;
        state->pending = 0;
        state->wakes.clear();
        if (!state->runtime)
        {
            return;
        }
        state->runtime->setOutputHandler({});
        state->runtime->setErrorHandler({});
        auto once = std::make_shared<bool>(false);
        state->runtime->cancel([state, once] {
            if (std::exchange(*once, true))
            {
                return;
            }
            // Leave provider acknowledgement frames before destroying the processor.
            QTimer::singleShot(0, state.get(), [state] { state->runtime.reset(); });
        });
    }

private:
    struct State : QObject, std::enable_shared_from_this<State>
    {
        std::shared_ptr<ManualClock>                     clock = std::make_shared<ManualClock>();
        std::unique_ptr<::Processor>                     runtime;
        ::Processor::Limits                              limits;
        QList<::Processor::Chunk>                        packets;
        QMap<QPair<quint64, int>, std::function<void()>> wakes;
        QStringList                                      errors;
        qsizetype                                        bytes    = 0;
        quint64                                          sequence = 0;
        int                                              capacity = 0;
        int                                              pending  = 0;
        bool                                             ready    = false;
        bool                                             closed   = false;

        void error(const QString& text)
        {
            if (errors.size() < 128)
            {
                errors.append(text.left(4096));
            }
        }
        ::Processor::Admission admit(const ::Processor::Chunk& chunk, std::function<void()> wake, quint64 id)
        {
            if (closed)
            {
                return ::Processor::Admission::Closed;
            }
            if (chunk.port < 0 || chunk.port >= runtime->outputCount() || chunk.bytes.size() > limits.maxBytes)
            {
                error("Invalid runner output port or payload size");
                return ::Processor::Admission::Closed;
            }
            const auto key = qMakePair(id, chunk.port);
            if (packets.size() >= capacity || chunk.bytes.size() > limits.maxBytes - bytes)
            {
                if (wake)
                {
                    wakes.insert(key, std::move(wake));
                }
                return ::Processor::Admission::WouldBlock;
            }
            wakes.remove(key);
            packets.append({QByteArray(chunk.bytes.constData(), chunk.bytes.size()), chunk.port});
            bytes += chunk.bytes.size();
            return ::Processor::Admission::Accepted;
        }
        void wake()
        {
            if (closed || packets.size() >= capacity)
            {
                return;
            }
            auto                       callbacks = std::exchange(wakes, {});
            const std::weak_ptr<State> weak      = this->shared_from_this();
            for (auto& callback : callbacks)
            {
                QTimer::singleShot(0, this, [weak, callback = std::move(callback)] {
                    if (auto state = weak.lock(); state && !state->closed)
                    {
                        callback();
                    }
                });
            }
        }
    };
    std::shared_ptr<State> _state;
};
} // namespace termaster::lineflow
