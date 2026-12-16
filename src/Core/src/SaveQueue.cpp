#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QThread>
#include <Termaster/Core/SaveQueue.h>
#include <condition_variable>
#include <deque>
#include <exception>
#include <mutex>
#include <thread>

namespace
{
Q_LOGGING_CATEGORY(saveDrainLog, "termaster.persistence.drain", QtInfoMsg)
} // namespace

struct SaveQueue::Data
{
    struct Job
    {
        Work       work;
        Completion completion;
        QString    error;
    };

    std::mutex              mutex;
    std::condition_variable changed;
    std::deque<Job>         pending;
    std::deque<Job>         finished;
    Completion              onError;
    std::thread             worker;
    bool                    active   = false;
    bool                    stopping = false;
};

SaveQueue::SaveQueue(QObject* parent) : QObject(parent), _data(std::make_unique<Data>())
{
    _data->worker = std::thread([this] {
        for (;;)
        {
            Data::Job job;
            {
                std::unique_lock lock(_data->mutex);
                _data->changed.wait(lock, [this] { return _data->stopping || !_data->pending.empty(); });
                if (_data->pending.empty() && _data->stopping)
                {
                    return;
                }
                job = std::move(_data->pending.front());
                _data->pending.pop_front();
                _data->active = true;
            }
            try
            {
                job.error = job.work();
            }
            catch (const std::exception& exception)
            {
                job.error = QString::fromUtf8(exception.what());
            }
            catch (...)
            {
                job.error = QStringLiteral("Unknown background save failure");
            }
            job.work = {};
            {
                std::lock_guard lock(_data->mutex);
                _data->finished.push_back(std::move(job));
                _data->active = false;
            }
            _data->changed.notify_all();
            QMetaObject::invokeMethod(this, [this] { _complete(); }, Qt::QueuedConnection);
        }
    });
}

SaveQueue::~SaveQueue()
{
    flush();
    {
        std::lock_guard lock(_data->mutex);
        _data->stopping = true;
    }
    _data->changed.notify_all();
    _data->worker.join();
}

bool SaveQueue::enqueue(Work work, Completion completion, QString* error)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (error)
    {
        error->clear();
    }
    std::lock_guard lock(_data->mutex);
    if (!work || _data->stopping || _data->pending.size() + _data->finished.size() >= 128)
    {
        if (error)
        {
            *error = QStringLiteral("Background save queue is full or stopped");
        }
        return false;
    }
    _data->pending.push_back({std::move(work), std::move(completion), {}});
    _data->changed.notify_one();
    return true;
}

void SaveQueue::flush()
{
    QElapsedTimer timer;
    timer.start();
    Q_ASSERT(QThread::currentThread() == thread());
    for (;;)
    {
        {
            std::unique_lock lock(_data->mutex);
            _data->changed.wait(lock, [this] { return !_data->active && _data->pending.empty(); });
        }
        _complete();
        std::lock_guard lock(_data->mutex);
        if (!_data->active && _data->pending.empty() && _data->finished.empty())
        {
            break;
        }
    }
    const auto elapsed = timer.elapsed();
    if (elapsed >= 250)
    {
        qCWarning(saveDrainLog) << "Slow save queue drain in ms" << elapsed;
    }
    else
    {
        qCDebug(saveDrainLog) << "Save queue drain in ms" << elapsed;
    }
}

void SaveQueue::setErrorHandler(Completion handler)
{
    _data->onError = std::move(handler);
}

void SaveQueue::_complete()
{
    std::deque<Data::Job> finished;
    {
        std::lock_guard lock(_data->mutex);
        finished.swap(_data->finished);
    }
    for (auto& job : finished)
    {
        if (job.completion)
        {
            job.completion(job.error);
        }
        if (!job.error.isEmpty() && _data->onError)
        {
            _data->onError(job.error);
        }
    }
}
