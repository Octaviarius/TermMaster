#pragma once

#include <QPointer>
#include <QThread>
#include <Termaster/Core/Processing/Lineflow/Task.h>
#include <Termaster/Core/Processing/PacketStorage.h>
#include <Termaster/Core/Processing/Processor.h>
#include <algorithm>
#include <deque>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace termaster::lineflow
{
enum class SendStatus
{
    Accepted,
    WouldBlock,
    Closed
};

class SendResult
{
    friend class OutputQueue;
    template <class T>
    friend class Runtime;
    using Ready = std::function<void(SendStatus)>;

public:
    explicit SendResult(SendStatus status) : _status(status)
    {
    }
    Q_DISABLE_COPY(SendResult)
    SendResult(SendResult&&)            = default;
    SendResult& operator=(SendResult&&) = default;

    SendStatus status() const
    {
        return _status;
    }

    bool await_ready()
    {
        if (std::exchange(_used, true))
        {
            throw std::logic_error("Send result already awaited");
        }
        if (_valid && !_valid())
        {
            throw std::logic_error("Send result outside its live context");
        }
        return _status != SendStatus::WouldBlock;
    }

    template <class P>
    void await_suspend(std::coroutine_handle<P> handle)
    {
        _wait = std::make_shared<detail::WaitState>();
        _wait->bind(handle);
        auto subscribe = std::move(_subscribe);
        if (!subscribe)
        {
            throw std::logic_error("No output admission route");
        }
        subscribe([weak = std::weak_ptr<detail::WaitState>(_wait)](SendStatus status) {
            if (auto state = weak.lock())
            {
                state->finish(status != SendStatus::Accepted);
            }
        });
    }

    SendStatus await_resume() const
    {
        if (_status == SendStatus::Closed || (_wait && _wait->expired))
        {
            throw std::runtime_error("Output route closed");
        }
        return SendStatus::Accepted;
    }

    void wait(Ready ready)
    {
        if (std::exchange(_used, true))
        {
            throw std::logic_error("Send result already awaited");
        }
        auto subscribe = std::move(_subscribe);
        if (subscribe)
        {
            subscribe(std::move(ready));
        }
        else
        {
            ready(_status);
        }
    }

private:
    SendStatus                         _status;
    bool                               _used = false;
    std::function<void(Ready)>         _subscribe;
    std::function<bool()>              _valid;
    std::shared_ptr<detail::WaitState> _wait;
};

/** Per-instance bounded admission. send() snapshots borrowed data on any thread.
 * Drain, notification registration and close belong to the owning Qt thread.
 */
class OutputQueue final : public QObject
{
    using Admit     = ::Processor::Admit;
    using Admission = ::Processor::Admission;
    using Done      = std::function<void(QString)>;
    using Ready     = std::function<void(SendStatus)>;
    struct Entry
    {
        ::Processor::Chunk    packet;
        Admit                 sink;
        Done                  delivered;
        Ready                 ready;
        std::function<void()> inserted;
        bool                  blocked = false;
        quint64               attempt = 0;
    };
    using Item = std::shared_ptr<Entry>;

public:
    OutputQueue(::Processor::Limits limits, Admit sink) : _limits(std::move(limits)), _sink(std::move(sink))
    {
    }
    Q_DISABLE_COPY_MOVE(OutputQueue)

    ~OutputQueue() override
    {
        close();
    }

    void beginResume()
    {
        ++_resuming;
    }
    void endResume()
    {
        if (--_resuming == 0)
        {
            _drain();
        }
    }

    SendResult send(const ::Processor::Chunk& packet,
                    Admit                     sink      = {},
                    Done                      delivered = {},
                    std::function<void()>     inserted  = {})
    {
        const auto size        = packet.bytes.size();
        bool       inlineDrain = false;
        {
            const std::lock_guard lock(_mutex);
            if (_closed)
            {
                return SendResult(SendStatus::Closed);
            }
            if (size > _limits.maxBytes || packet.port < 0 || packet.port >= 32)
            {
                throw std::length_error("Invalid Lineflow output port or packet size");
            }
            const bool blocked = !_fits(size) || !_waiters.empty();
            if (blocked)
            {
                qsizetype retained = 0;
                std::erase_if(_held, [&](const auto& weak) {
                    auto item = weak.lock();
                    if (item)
                    {
                        retained += item->packet.bytes.size();
                    }
                    return !item;
                });
                if (qsizetype(_held.size()) >= _limits.maxChunks || size > _limits.maxBytes - retained)
                {
                    throw std::length_error("Lineflow blocked send budget exceeded");
                }
            }
            auto entry    = std::make_shared<Entry>();
            entry->packet = packet;
            if (QThread::currentThread() == thread())
            {
                retainPacketBytes(entry->packet.bytes, "lineflow.output");
            }
            else
            {
                entry->packet.bytes = QByteArray(packet.bytes.constData(), size);
            }
            entry->sink      = std::move(sink);
            entry->delivered = std::move(delivered);
            if (blocked)
            {
                entry->inserted = std::move(inserted);
                _held.push_back(entry);
                SendResult result(SendStatus::WouldBlock);
                result._subscribe = [guard = QPointer<OutputQueue>(this), entry](Ready ready) {
                    if (guard)
                    {
                        guard->_wait(entry, std::move(ready));
                    }
                    else
                    {
                        ready(SendStatus::Closed);
                    }
                };
                return result;
            }
            _bytes += size;
            _entries.push_back(std::move(entry));
            inlineDrain = QThread::currentThread() == thread() && !_draining && !_resuming;
            if (!inlineDrain && QThread::currentThread() != thread())
            {
                _post();
            }
        }
        if (inserted)
        {
            inserted();
        }
        if (inlineDrain)
        {
            _drain();
        }
        return SendResult(SendStatus::Accepted);
    }

    void close()
    {
        std::deque<Item> entries;
        std::deque<Item> waiters;
        {
            const std::lock_guard lock(_mutex);
            if (std::exchange(_closed, true))
            {
                return;
            }
            entries.swap(_entries);
            waiters.swap(_waiters);
            _bytes = 0;
            for (auto& weak : _held)
            {
                if (auto entry = weak.lock())
                {
                    entry->packet.bytes.clear();
                }
            }
            _held.clear();
        }
        for (const auto& item : waiters)
        {
            if (item->ready)
            {
                item->ready(SendStatus::Closed);
            }
        }
        for (const auto& item : entries)
        {
            if (item->delivered)
            {
                item->delivered(QString("Output queue closed"));
            }
        }
    }

private:
    ::Processor::Limits               _limits;
    Admit                             _sink;
    std::mutex                        _mutex;
    std::deque<Item>                  _entries;
    std::deque<Item>                  _waiters;
    std::vector<std::weak_ptr<Entry>> _held;
    qsizetype                         _bytes    = 0;
    bool                              _closed   = false;
    bool                              _posted   = false;
    bool                              _draining = false;
    int                               _resuming = 0;

    bool _fits(qsizetype size) const
    {
        return qsizetype(_entries.size()) < _limits.maxChunks && size <= _limits.maxBytes - _bytes;
    }

    void _post()
    {
        if (std::exchange(_posted, true))
        {
            return;
        }
        QMetaObject::invokeMethod(
            this,
            [this] {
                {
                    const std::lock_guard lock(_mutex);
                    _posted = false;
                }
                _drain();
            },
            Qt::QueuedConnection);
    }

    void _wait(const Item& entry, Ready ready)
    {
        if (QThread::currentThread() != thread())
        {
            throw std::logic_error("Send wait must run on owner thread");
        }
        {
            const std::lock_guard lock(_mutex);
            if (!_closed)
            {
                entry->ready = std::move(ready);
                _waiters.push_back(entry);
                _post();
                return;
            }
        }
        ready(SendStatus::Closed);
    }

    Item _next()
    {
        quint32 blocked = 0;
        for (const auto& item : _entries)
        {
            const auto bit = quint32(1) << item->packet.port;
            if (item->blocked)
            {
                blocked |= bit;
            }
            if (!(blocked & bit))
            {
                return item;
            }
        }
        return {};
    }

    void _drain()
    {
        QPointer<OutputQueue> guard(this);
        std::unique_lock      lock(_mutex);
        if (_closed || _draining || _resuming)
        {
            return;
        }
        _draining = true;
        for (int step = 0; step < std::max(1, _limits.eventBudget); ++step)
        {
            if (!_waiters.empty() && _fits(_waiters.front()->packet.bytes.size()))
            {
                auto entry = _waiters.front();
                _waiters.pop_front();
                std::erase_if(_held, [&](const auto& weak) { return weak.expired() || weak.lock() == entry; });
                _bytes += entry->packet.bytes.size();
                _entries.push_back(entry);
                auto ready = std::move(entry->ready);
                lock.unlock();
                if (entry->inserted)
                {
                    entry->inserted();
                }
                ready(SendStatus::Accepted);
                if (!guard)
                {
                    return;
                }
                lock.lock();
                if (_closed)
                {
                    return;
                }
                continue;
            }

            auto entry = _next();
            if (!entry)
            {
                _draining = false;
                return;
            }
            const auto attempt = ++entry->attempt;
            entry->blocked     = true;
            lock.unlock();
            auto wake = [guard, weak = std::weak_ptr<Entry>(entry), attempt] {
                if (!guard)
                {
                    return;
                }
                const std::lock_guard lock(guard->_mutex);
                if (auto item = weak.lock(); item && item->attempt == attempt && item->blocked && !guard->_closed)
                {
                    item->blocked = false;
                    guard->_post();
                }
            };
            Admission result = Admission::Closed;
            QString   error;
            try
            {
                auto sink = entry->sink ? entry->sink : _sink;
                if (sink)
                {
                    result = sink(entry->packet, std::move(wake));
                }
            }
            catch (const std::exception& e)
            {
                error = QString::fromUtf8(e.what()).left(1024);
            }
            catch (...)
            {
                error = QString("Lineflow output failed");
            }
            if (!guard)
            {
                return;
            }
            lock.lock();
            if (_closed)
            {
                return;
            }
            if (result == Admission::WouldBlock)
            {
                continue;
            }
            _bytes -= entry->packet.bytes.size();
            std::erase(_entries, entry);
            entry->blocked = false;
            if (result == Admission::Closed && error.isEmpty())
            {
                error = QString("Output route closed");
            }
            lock.unlock();
            if (entry->delivered)
            {
                entry->delivered(std::move(error));
            }
            if (!guard)
            {
                return;
            }
            lock.lock();
            if (_closed)
            {
                return;
            }
        }
        _draining = false;
        if (!_entries.empty() || !_waiters.empty())
        {
            _post();
        }
    }
};
} // namespace termaster::lineflow
