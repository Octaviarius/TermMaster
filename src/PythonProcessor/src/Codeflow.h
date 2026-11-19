#pragma once

#include <QVariantMap>
#include <Termaster/Core/Processing/ProcessorCatalog.h>
#include <atomic>
#include <memory>

class EmbeddedService;

/** Python source inspection and bounded isolated Codeflow execution. */
class Codeflow
{
public:
    static QString                defaultPython();
    static QString                hostScript();
    static QString                templateSource(int channels = 2);
    static bool                   isInline(const QString& id);
    static QVariantMap            inlineDefinition(const QString&     id,
                                                   const QString&     title,
                                                   int                channels,
                                                   const QVariantMap& configuration);
    static QVariantMap            inlineConfiguration(const QVariantMap& definition);
    static ProcessorCatalog::Type inlineType(int channels, std::shared_ptr<EmbeddedService> runtime = {});
    /** Blocking inspection for a worker thread; never call on the GUI thread. */
    static QVariantMap                inspect(const QVariantMap&                source,
                                              QString*                          error     = nullptr,
                                              std::shared_ptr<std::atomic_bool> cancelled = {});
    static QVariantMap                definition(const QString&     id,
                                                 const QString&     title,
                                                 const QVariantMap& source,
                                                 const QVariantMap& description);
    static ProcessorCatalog::Provider provider(std::shared_ptr<EmbeddedService> runtime = {});
    static std::shared_ptr<const ProcessorCatalog::SourceTools> sourceTools();
    static void registerProvider(ProcessorCatalog& catalog, const QString& owner = "test.python");
};
