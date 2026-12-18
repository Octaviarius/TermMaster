#pragma once

#include <QPointer>
#include <QThread>
#include <QTimer>
#include <Termaster/Core/Processing/Lineflow/OutputQueue.h>
#include <algorithm>
#include <stdexcept>
#include <stop_token>
#include <utility>
#include <vector>

namespace termaster::lineflow
{
namespace detail
{
    /** The owner retains this object until every producer thread has joined. */
    class Producers
    {
    public:
        using Work = std::function<void(std::stop_token)>;

        Producers(QObject*                     owner,
                  const ::Processor::Limits&   limits,
                  std::function<void(QString)> failed,
                  std::function<void()>        drained) :
            _owner(owner), _limits(limits), _failed(std::move(failed)), _drained(std::move(drained))
        {
        }

        Q_DISABLE_COPY_MOVE(Producers)

        void add(Work work)
        {
            if (_owner->thread() != QThread::currentThread() || _closed || !work)
            {
                throw std::logic_error("Producer requires a live node on its owner thread");
            }
            if (_workers.size() + _pending.size() >= size_t(std::clamp(_limits.maxInstances, 0, 32)))
            {
                throw std::length_error("Lineflow producer limit exceeded");
            }
            if (_active)
            {
                _launch(std::move(work));
            }
            else
            {
                _pending.push_back(std::move(work));
            }
        }

        void activate()
        {
            if (_closed)
            {
                return;
            }
            _active      = true;
            auto pending = std::exchange(_pending, {});
            for (auto& work : pending)
            {
                _launch(std::move(work));
            }
        }

        bool drained() const
        {
            return _workers.empty();
        }

        void close()
        {
            if (_closed)
            {
                return;
            }
            _closed = true;
            _pending.clear();
            _stop.request_stop();
        }

    private:
        QObject*                     _owner;
        const ::Processor::Limits&   _limits;
        std::function<void(QString)> _failed;
        std::function<void()>        _drained;
        std::stop_source             _stop;
        std::vector<Work>            _pending;
        std::vector<QThread*>        _workers;
        bool                         _active = false;
        bool                         _closed = false;

        void _launch(Work work)
        {
            auto* worker = QThread::create([this, work = std::move(work), stop = _stop.get_token()] {
                QString error;
                try
                {
                    work(stop);
                }
                catch (const std::exception& e)
                {
                    error = QString::fromUtf8(e.what()).left(1024);
                }
                catch (...)
                {
                    error = QString("Lineflow producer failed");
                }
                if (!error.isEmpty())
                {
                    QMetaObject::invokeMethod(
                        _owner,
                        [this, error] {
                            if (!_closed)
                            {
                                _failed(error);
                            }
                        },
                        Qt::QueuedConnection);
                }
            });
            _workers.push_back(worker);
            QObject::
                connect(worker, &QThread::finished, _owner, [this, worker] { _join(worker); }, Qt::QueuedConnection);
            worker->start();
        }

        void _join(QThread* worker)
        {
            // finished precedes thread-local destruction. Never hold the owner loop waiting for it.
            if (!worker->wait(0))
            {
                QTimer::singleShot(1, _owner, [this, worker] { _join(worker); });
                return;
            }
            std::erase(_workers, worker);
            delete worker;
            if (_closed && drained())
            {
                _drained();
            }
        }
    };
} // namespace detail
} // namespace termaster::lineflow
