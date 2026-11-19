#pragma once

#include <QMap>
#include <QStringList>
#include <Termaster/Core/Processing/Processor.h>
#include <atomic>
#include <memory>

class QTextDocument;
class QSyntaxHighlighter;

/** Pure host catalog ABI. Plugins link this SDK and Qt, never a static Core copy. */
class ProcessorCatalog
{
public:
    struct Type
    {
        using Factory = std::function<
            std::unique_ptr<Processor>(const QVariantMap&, const Processor::Limits&, QString*)>;

        QString     id;
        QString     title;
        QByteArray  settingsSchema;
        Factory     create;
        QString     kind = QStringLiteral("native");
        QString     origin;
        QVariantMap defaults;
        QVariantMap editor;
        QVariantMap definition;
        QStringList references;
        bool        available = true;
        QString     unavailableReason;
        QString     group;
        int         inputCount  = 1;
        int         outputCount = 1;
        QStringList inputNames;
        QStringList outputNames;
    };

    /** Language-owned services used by the common source editor. A registry snapshot
     * retains the provider until callbacks, highlighters and editor jobs are destroyed.
     */
    struct SourceTools
    {
        struct EnvironmentAction
        {
            QString                                                        title;
            QString                                                        fileFilter;
            bool                                                           directory = false;
            std::function<QStringList(const QString&, const QStringList&)> arguments;
            std::function<QString(const QString&)>                         resultingExecutable;
        };
        QString                                                                                     kind;
        QString                                                                                     title;
        QString                                                                                     inlineTitle;
        QString                                                                                     runtimeKey;
        QString                                                                                     fileFilter;
        QString                                                                                     defaultFile;
        QString                                                                                     defaultClass;
        QString                                                                                     runtimeTitle;
        QString                                                                                     helpTopic;
        QString                                                                                     iconName;
        QString                                                                                     newActionId;
        QString                                                                                     newActionTitle;
        QString                                                                                     lineComment;
        QString                                                                                     indentAfter;
        int                                                                                         indentWidth = 4;
        QList<EnvironmentAction>                                                                    environmentActions;
        std::function<QString()>                                                                    defaultRuntime;
        std::function<QString(int)>                                                                 templateSource;
        std::function<QVariantMap(const QVariantMap&, QString*, std::shared_ptr<std::atomic_bool>)> inspect;
        std::function<QVariantMap(const QString&, const QString&, const QVariantMap&, const QVariantMap&)> definition;
        std::function<QVariantMap(const QString&, const QString&, int, const QVariantMap&)> inlineDefinition;
        std::function<QVariantMap(const QVariantMap&)>                                      inlineConfiguration;
        std::function<QSyntaxHighlighter*(QTextDocument*)>                                  highlighter;
        std::function<bool(const QVariantMap&, QString*)>                                   validateInline;
    };

    /** Source validation is static and must not execute user code. Preparation may
     * compile source lazily, but must not construct a runtime. The returned factory
     * uses its final configuration argument. Copy referenced factories before
     * returning; every factory invocation must produce independent state.
     */
    struct Provider
    {
        using References = QMap<QString, Type::Factory>;
        std::shared_ptr<const SourceTools>                sourceTools;
        std::function<bool(const QVariantMap&, QString*)> validate;
        std::function<
            Type::
                Factory(const QVariantMap&, const QVariantMap&, const References&, const Processor::Limits&, QString*)>
            prepare;
    };

    virtual ~ProcessorCatalog() = default;

    /** Throws when metadata, schema or resolved default configuration is invalid. */
    virtual void registerType(const QString& owner, Type type)                                         = 0;
    virtual void registerProvider(const QString& owner, const QString& id, Provider provider)          = 0;
    virtual bool unregisterProvider(const QString& owner, const QString& id, QString* error = nullptr) = 0;
    virtual bool unregisterType(const QString& owner, const QString& id, QString* error = nullptr)     = 0;
};
