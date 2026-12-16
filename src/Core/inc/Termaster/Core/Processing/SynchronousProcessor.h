#pragma once

#include <QPointer>
#include <QThread>
#include <Termaster/Core/Processing/Processor.h>
#include <utility>

/** Owner-thread adapter for bounded synchronous transforms. Callbacks must not throw.
 * The caller retains the instance and plugin through the call and cancellation acknowledgement.
 */
class SynchronousProcessor : public Processor
{
public:
    AcceptResult accept(Chunk input, Callbacks callbacks) final
    {
        if (QThread::currentThread() != thread() || _stopped || input.port < 0 || input.port >= inputCount()
            || input.bytes.size() > _maxBytes || _maxChunks < 1 || !callbacks.completed)
        {
            return AcceptResult::Rejected;
        }
        if (_busy)
        {
            return AcceptResult::WouldBlock;
        }

        _busy = true;
        Output  output(_maxBytes, _maxChunks, outputCount());
        QString error;
        try
        {
            error = _process(std::move(input), output);
        }
        catch (...)
        {
            error = QString::fromLatin1("Synchronous processor threw an exception");
        }
        if (output._invalid && error.isEmpty())
        {
            error = QString::fromLatin1("Invalid output port or output budget exceeded");
        }

        QPointer<SynchronousProcessor> guard(this);
        if (error.isEmpty() && callbacks.output)
        {
            for (auto& chunk : output._chunks)
            {
                if (!guard || _stopped)
                {
                    break;
                }
                callbacks.output(std::move(chunk));
            }
        }
        if (guard && !_stopped)
        {
            callbacks.completed(QString(error.constData(), error.size()));
        }
        if (guard)
        {
            _busy        = false;
            auto waiters = std::exchange(_waiters, {});
            for (auto& ready : waiters)
            {
                ready();
            }
        }
        return AcceptResult::Accepted;
    }

    void cancel(std::function<void()> ready) final
    {
        if (!_stopped)
        {
            _stopped = true;
            _reset();
        }
        if (ready)
        {
            if (_busy)
            {
                _waiters.append(std::move(ready));
            }
            else
            {
                ready();
            }
        }
    }

protected:
    /** Invocation-local staging. A failed append discards the entire invocation's output. */
    class Output
    {
    public:
        bool append(QByteArray bytes, int port = 0)
        {
            if (_invalid || port < 0 || port >= _ports || bytes.size() > _remaining || _chunks.size() >= _limit)
            {
                _invalid = true;
                return false;
            }
            _remaining -= bytes.size();
            if (bytes.capacity() == 0)
            {
                bytes = QByteArray(bytes.constData(), bytes.size());
            }
            _chunks.append(Chunk {std::move(bytes), port});
            return true;
        }

    private:
        friend class SynchronousProcessor;
        QList<Chunk> _chunks;
        qsizetype    _remaining;
        qsizetype    _limit;
        int          _ports;
        bool         _invalid = false;

        Output(qsizetype bytes, qsizetype chunks, int ports) : _remaining(bytes), _limit(chunks), _ports(ports)
        {
        }
    };

    explicit SynchronousProcessor(const Limits& limits) : _maxBytes(limits.maxBytes), _maxChunks(limits.maxChunks)
    {
    }
    virtual QString _process(Chunk input, Output& output) = 0;
    virtual void    _reset() noexcept
    {
    }

private:
    qsizetype                    _maxBytes;
    qsizetype                    _maxChunks;
    bool                         _busy    = false;
    bool                         _stopped = false;
    QList<std::function<void()>> _waiters;
};
