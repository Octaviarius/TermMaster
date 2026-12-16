#pragma once
#include <QByteArray>
#include <QLoggingCategory>

/** Retain packet bytes across asynchronous and provider lifetime boundaries. */
inline void retainPacketBytes(QByteArray& bytes, const char* boundary)
{
    static const QLoggingCategory trace("termaster.processing.copies", QtInfoMsg);
    // Qt 6 raw views and literals have no allocated capacity. Also avoid pinning
    // large backing allocations when only a short slice counts against a queue.
    const bool copy = bytes.capacity() == 0 || bytes.capacity() - bytes.size() > qMax(qsizetype(64), bytes.size());
    if (trace.isDebugEnabled())
    {
        qCDebug(trace) << boundary << "bytes" << bytes.size() << "copied" << (copy ? bytes.size() : 0);
    }
    if (copy)
    {
        bytes = QByteArray(bytes.constData(), bytes.size());
    }
}
