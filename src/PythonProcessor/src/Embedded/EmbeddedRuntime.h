#pragma once

#include <QString>
#include <Termaster/Core/Processing/Processor.h>
#include <atomic>
#include <memory>

#ifdef TERMASTER_EMBEDDED_BUILD
#define TERMASTER_EMBEDDED_API Q_DECL_EXPORT
#else
#define TERMASTER_EMBEDDED_API Q_DECL_IMPORT
#endif

/** Explicit single-interpreter owner; finalize on the initializing
 * thread only after every processor has acknowledged cancellation and workers joined.
 * Arbitrary Python/native calls have no forced cancellation or memory isolation.
 */
class TERMASTER_EMBEDDED_API EmbeddedRuntime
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
    bool                              initialized() const;
    QString                           version() const;
    int                               instanceCount() const;

private:
    struct Data;
    std::unique_ptr<Data> _data;
};

/** Optional helper entry points; the application backend resolves these lazily. */
extern "C" TERMASTER_EMBEDDED_API EmbeddedRuntime* termasterEmbeddedStart(const QString& home,
                                                                          const QString& sdk,
                                                                          const QString& host,
                                                                          QString*       error);
extern "C" TERMASTER_EMBEDDED_API bool             termasterEmbeddedStop(EmbeddedRuntime* runtime, QString* error);
extern "C" TERMASTER_EMBEDDED_API Processor*       termasterEmbeddedCreate(const QVariantMap&       source,
                                                                           const QVariantMap&       parameters,
                                                                           const Processor::Limits& limits,
                                                                           QString*                 error);
