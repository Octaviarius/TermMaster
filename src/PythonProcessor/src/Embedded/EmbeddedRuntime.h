#pragma once

#include <QString>
#include <Termaster/Core/Processing/Processor.h>
#include <atomic>
#include <memory>

/** Explicit single-interpreter prototype owner; finalize on the initializing
 * thread only after every processor has acknowledged cancellation and workers joined.
 * Arbitrary Python/native calls have no forced cancellation or memory isolation.
 */
class EmbeddedRuntime
{
public:
    EmbeddedRuntime();
    ~EmbeddedRuntime();
    Q_DISABLE_COPY_MOVE(EmbeddedRuntime)

    bool                              initialize(const QString& pythonHome,
                                                 const QString& sdkRoot,
                                                 const QString& hostFile,
                                                 QString*       error = nullptr);
    bool                              finalize(QString* error = nullptr);
    static std::unique_ptr<Processor> create(const QVariantMap&       source,
                                             const QVariantMap&       parameters,
                                             const Processor::Limits& limits,
                                             QString*                 error = nullptr);
    QString                           version() const;
    int                               instanceCount() const;

private:
    struct Data;
    std::unique_ptr<Data> _data;
};
