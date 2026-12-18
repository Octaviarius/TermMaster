#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <algorithm>
#include <chrono>
#include <coroutine>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace termaster::lineflow
{
class Timeout : public std::runtime_error
{
public:
    Timeout() : std::runtime_error("Lineflow wait timed out")
    {
    }
};

/** Owner-thread clock for deterministic packet tests. Production waits use Qt timers. */
class ManualClock
{
public:
    qint64 milliseconds() const
    {
        return _now;
    }

    void advance(std::chrono::milliseconds delta)
    {
        if (delta.count() < 0 || delta.count() > std::numeric_limits<qint64>::max() - _now)
        {
            throw std::invalid_argument("Invalid clock advance");
        }
        _now         += delta.count();
        auto pending  = std::exchange(_pending, {});
        for (auto& entry : pending)
        {
            if (entry.guard.expired())
            {
                continue;
            }
            if (entry.when <= _now)
            {
                entry.fire();
            }
            else
            {
                _pending.push_back(std::move(entry));
            }
        }
    }

    void schedule(int delay, std::weak_ptr<void> guard, std::function<void()> fire)
    {
        if (_now > std::numeric_limits<qint64>::max() - delay)
        {
            throw std::overflow_error("Clock deadline overflow");
        }
        std::erase_if(_pending, [](const auto& entry) { return entry.guard.expired(); });
        _pending.push_back({_now + delay, std::move(guard), std::move(fire)});
    }

private:
    struct Entry
    {
        qint64                when;
        std::weak_ptr<void>   guard;
        std::function<void()> fire;
    };
    qint64             _now = 0;
    std::vector<Entry> _pending;
};

namespace detail
{
    struct TaskPromise
    {
        ManualClock*                                 clock = nullptr;
        QObject*                                     owner = nullptr;
        std::function<void(std::coroutine_handle<>)> resume;
        std::coroutine_handle<>                      continuation;
        std::exception_ptr                           error;

        std::suspend_always initial_suspend() noexcept
        {
            return {};
        }
        struct Final
        {
            bool await_ready() const noexcept
            {
                return false;
            }
            template <class P>
            std::coroutine_handle<> await_suspend(std::coroutine_handle<P> handle) const noexcept
            {
                auto next = handle.promise().continuation;
                return next ? next : std::noop_coroutine();
            }
            void await_resume() const noexcept
            {
            }
        };
        Final final_suspend() noexcept
        {
            return {};
        }
        void unhandled_exception() noexcept
        {
            error = std::current_exception();
        }
    };
    template <class T>
    struct TaskValue : TaskPromise
    {
        std::optional<T> value;
        template <class U>
        void return_value(U&& result)
        {
            value.emplace(std::forward<U>(result));
        }
    };
    template <>
    struct TaskValue<void> : TaskPromise
    {
        void return_void() noexcept
        {
        }
    };
} // namespace detail

template <class T = void>
class Task
{
public:
    struct promise_type : detail::TaskValue<T>
    {
        Task get_return_object() noexcept
        {
            return Task(std::coroutine_handle<promise_type>::from_promise(*this));
        }
    };
    using Handle = std::coroutine_handle<promise_type>;

    Task() = default;
    Task(Task&& other) noexcept : _handle(std::exchange(other._handle, {}))
    {
    }
    Task& operator=(Task&& other) noexcept
    {
        if (this != &other)
        {
            if (_handle)
            {
                _handle.destroy();
            }
            _handle = std::exchange(other._handle, {});
        }
        return *this;
    }
    Task(const Task&)            = delete;
    Task& operator=(const Task&) = delete;
    ~Task()
    {
        if (_handle)
        {
            _handle.destroy();
        }
    }

    Handle handle() const noexcept
    {
        return _handle;
    }
    T result()
    {
        if (!_handle || !_handle.done())
        {
            throw std::logic_error("Task has not completed");
        }
        auto& promise = _handle.promise();
        if (promise.error)
        {
            std::rethrow_exception(promise.error);
        }
        if constexpr (!std::is_void_v<T>)
        {
            if (!promise.value)
            {
                throw std::logic_error("Task result already consumed");
            }
            T value = std::move(*promise.value);
            promise.value.reset();
            return value;
        }
    }
    bool await_ready() const noexcept
    {
        return !_handle || _handle.done();
    }
    template <class P>
    std::coroutine_handle<> await_suspend(std::coroutine_handle<P> parent)
    {
        auto& promise        = _handle.promise();
        promise.clock        = parent.promise().clock;
        promise.owner        = parent.promise().owner;
        promise.resume       = parent.promise().resume;
        promise.continuation = parent;
        return _handle;
    }
    T await_resume()
    {
        return result();
    }

private:
    Handle _handle;
    explicit Task(Handle handle) : _handle(handle)
    {
    }
};

namespace detail
{
    template <class Rep, class Period>
    int milliseconds(std::chrono::duration<Rep, Period> duration)
    {
        const auto value = std::chrono::duration<long double, std::milli>(duration).count();
        if (!(value >= 0) || value > std::numeric_limits<int>::max())
        {
            throw std::invalid_argument("Wait duration is outside timer range");
        }
        return static_cast<int>(std::chrono::ceil<std::chrono::milliseconds>(duration).count());
    }
    struct WaitState : std::enable_shared_from_this<WaitState>
    {
        bool                                         done    = false;
        bool                                         expired = false;
        bool                                         live    = true;
        ManualClock*                                 clock   = nullptr;
        QPointer<QObject>                            owner;
        std::function<void(std::coroutine_handle<>)> resume;
        std::coroutine_handle<>                      handle;
        std::unique_ptr<QTimer>                      timer;

        void finish(bool timeout)
        {
            if (done || !live)
            {
                return;
            }
            done    = true;
            expired = timeout;
            if (timer)
            {
                timer->stop();
            }
            const std::weak_ptr<WaitState> weak = shared_from_this();
            if (owner)
            {
                QMetaObject::invokeMethod(
                    owner,
                    [weak] {
                        if (auto state = weak.lock(); state && state->live && state->owner && state->resume)
                        {
                            state->resume(state->handle);
                        }
                    },
                    Qt::QueuedConnection);
            }
        }
        template <class P>
        void bind(std::coroutine_handle<P> value)
        {
            clock  = value.promise().clock;
            owner  = value.promise().owner;
            resume = value.promise().resume;
            handle = value;
            if (!owner || !resume)
            {
                throw std::logic_error("Wait requires an active Lineflow context");
            }
        }
        void arm(int delay)
        {
            if (clock)
            {
                auto weak = weak_from_this();
                clock->schedule(delay, weak, [weak] {
                    if (auto state = weak.lock())
                    {
                        state->finish(true);
                    }
                });
                return;
            }
            timer = std::make_unique<QTimer>();
            timer->setTimerType(Qt::PreciseTimer);
            timer->setSingleShot(true);
            const std::weak_ptr<WaitState> weak = shared_from_this();
            QObject::connect(timer.get(), &QTimer::timeout, owner, [weak] {
                if (auto state = weak.lock())
                {
                    state->finish(true);
                }
            });
            timer->start(delay);
        }
    };
} // namespace detail

class Sleep
{
public:
    explicit Sleep(int delay) : _delay(delay), _state(std::make_shared<detail::WaitState>())
    {
    }
    Sleep(Sleep&&)      = default;
    Sleep(const Sleep&) = delete;
    ~Sleep()
    {
        if (_state)
        {
            _state->live = false;
        }
    }
    bool await_ready() const noexcept
    {
        return false;
    }
    template <class P>
    void await_suspend(std::coroutine_handle<P> handle)
    {
        _state->bind(handle);
        _state->arm(_delay);
    }
    void await_resume() const noexcept
    {
    }

private:
    int                                _delay;
    std::shared_ptr<detail::WaitState> _state;
};
template <class Rep, class Period>
Sleep sleep(std::chrono::duration<Rep, Period> duration)
{
    return Sleep(detail::milliseconds(duration));
}

/** Manual-reset event. All methods and waiting tasks share the owning Qt thread. */
class Event
{
private:
    struct State
    {
        bool                                          set = false;
        std::vector<std::weak_ptr<detail::WaitState>> waiters;
    };
    std::shared_ptr<State> _state = std::make_shared<State>();

public:
    class Wait
    {
    public:
        explicit Wait(std::shared_ptr<State> event) :
            _event(std::move(event)), _wait(std::make_shared<detail::WaitState>())
        {
        }
        Wait(Wait&&)      = default;
        Wait(const Wait&) = delete;
        ~Wait()
        {
            if (_wait)
            {
                _wait->live = false;
            }
        }
        bool await_ready() const noexcept
        {
            return _event->set;
        }
        template <class P>
        void await_suspend(std::coroutine_handle<P> handle)
        {
            _wait->bind(handle);
            std::erase_if(_event->waiters, [](const auto& weak) {
                auto waiter = weak.lock();
                return !waiter || !waiter->live || waiter->done;
            });
            _event->waiters.push_back(_wait);
            if (_timeout)
            {
                _wait->arm(*_timeout);
            }
        }
        void await_resume() const
        {
            if (_wait->expired)
            {
                throw Timeout();
            }
        }
        Wait&& timeout(int delay) &&
        {
            _timeout = delay;
            return std::move(*this);
        }

    private:
        std::shared_ptr<State>             _event;
        std::shared_ptr<detail::WaitState> _wait;
        std::optional<int>                 _timeout;
    };
    Event()                        = default;
    Event(const Event&)            = delete;
    Event& operator=(const Event&) = delete;
    void   clear()
    {
        _state->set = false;
    }
    void set()
    {
        _state->set  = true;
        auto waiters = std::move(_state->waiters);
        _state->waiters.clear();
        for (const auto& weak : waiters)
        {
            if (auto waiter = weak.lock())
            {
                waiter->finish(false);
            }
        }
    }
    Wait wait()
    {
        return Wait(_state);
    }
};
template <class Rep, class Period>
Event::Wait waitFor(Event::Wait wait, std::chrono::duration<Rep, Period> duration)
{
    return std::move(wait).timeout(detail::milliseconds(duration));
}
} // namespace termaster::lineflow
