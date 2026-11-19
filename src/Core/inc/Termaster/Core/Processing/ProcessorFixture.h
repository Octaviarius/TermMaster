#pragma once

#include <Termaster/Core/Processing/ProcessorRegistry.h>
#include <atomic>

/** Bounded synthetic packet execution on an owned worker, independent of source language. */
class ProcessorFixture
{
public:
    static QVariantMap run(std::shared_ptr<const ProcessorRegistry::Prepared> prepared,
                           const QString&                                     directory,
                           int                                                port,
                           const QByteArray&                                  data,
                           int                                                durationMs,
                           QString*                                           error     = nullptr,
                           std::shared_ptr<std::atomic_bool>                  cancelled = {});
};
