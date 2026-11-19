#pragma once

#include <Termaster/Core/Processing/Processor.h>
#include <memory>

/** Lazy optional interpreter owner. Factories and returned processors retain it;
 * initialization and finalization run on its dedicated owner thread.
 */
class EmbeddedService : public std::enable_shared_from_this<EmbeddedService>
{
public:
    EmbeddedService();
    ~EmbeddedService();
    Q_DISABLE_COPY_MOVE(EmbeddedService)

    static bool                compatible(const QVariantMap& source, QString* error);
    std::unique_ptr<Processor> create(const QVariantMap&       source,
                                      const QVariantMap&       parameters,
                                      const Processor::Limits& limits,
                                      const QVariantMap&       reported,
                                      QString*                 error);

private:
    struct Data;
    std::unique_ptr<Data> _data;
};
