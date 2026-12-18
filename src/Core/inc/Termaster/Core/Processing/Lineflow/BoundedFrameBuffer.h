#pragma once

#include <QByteArray>
#include <QList>
#include <optional>
#include <stdexcept>

namespace termaster::lineflow
{
/** Delimiters remain in each frame. A null delimiter selects a one-byte unsigned length prefix. */
class BoundedFrameBuffer
{
public:
    explicit BoundedFrameBuffer(qsizetype                 maxBytes  = 65536,
                                qsizetype                 maxFrames = 1024,
                                std::optional<QByteArray> delimiter = QByteArray("\n")) :
        _maxBytes(maxBytes), _maxFrames(maxFrames), _delimiter(std::move(delimiter))
    {
        if (_maxBytes < 1 || _maxFrames < 1 || (_delimiter && (_delimiter->isEmpty() || _delimiter->size() > maxBytes)))
        {
            throw std::invalid_argument("Invalid framing limits or delimiter");
        }
    }

    void reset()
    {
        _pending.clear();
    }

    QList<QByteArray> feed(QByteArrayView data)
    {
        if (data.size() > _maxBytes - _pending.size())
        {
            reset();
            throw std::length_error("Frame byte limit exceeded, buffer reset");
        }
        const auto previous = _pending.size();
        _pending.append(data);
        QList<QByteArray> frames;
        qsizetype         offset = 0;
        while (offset < _pending.size())
        {
            qsizetype end;
            if (_delimiter)
            {
                const auto search = qMax(offset, previous - _delimiter->size() + 1);
                const auto index  = _pending.indexOf(*_delimiter, search);
                if (index < 0)
                {
                    break;
                }
                end = index + _delimiter->size();
            }
            else
            {
                end = offset + 1 + quint8(_pending.at(offset));
                if (end > _pending.size())
                {
                    break;
                }
                ++offset;
            }
            if (frames.size() >= _maxFrames)
            {
                reset();
                throw std::length_error("Frame count limit exceeded, buffer reset");
            }
            frames.append(_pending.sliced(offset, end - offset));
            offset = end;
        }
        _pending.remove(0, offset);
        return frames;
    }

private:
    qsizetype                 _maxBytes;
    qsizetype                 _maxFrames;
    std::optional<QByteArray> _delimiter;
    QByteArray                _pending;
};
} // namespace termaster::lineflow
