#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QThread>
#include <functional>

/** Owner-thread FIFO. Each device posts one wakeup and retains its own bounded packets. */
class TerminalDispatchQueue final : public QObject
{
public:
    using QObject::QObject;

    void post(QObject* target, std::function<void()> work)
    {
        Q_ASSERT(thread() == QThread::currentThread() && target->thread() == thread());
        _pending.enqueue({target, std::move(work)});
        if (!_scheduled)
        {
            _scheduled = true;
            QMetaObject::invokeMethod(this, &TerminalDispatchQueue::_run, Qt::QueuedConnection);
        }
    }

private:
    struct Wakeup
    {
        QPointer<QObject>     target;
        std::function<void()> work;
    };

    QQueue<Wakeup> _pending;
    bool           _scheduled = false;

    void _run()
    {
        QElapsedTimer slice;
        slice.start();
        while (!_pending.isEmpty() && slice.elapsed() < 7)
        {
            auto wakeup = _pending.dequeue();
            if (wakeup.target)
            {
                wakeup.work();
            }
        }
        if (_pending.isEmpty())
        {
            _scheduled = false;
        }
        else
        {
            QMetaObject::invokeMethod(this, &TerminalDispatchQueue::_run, Qt::QueuedConnection);
        }
    }
};
