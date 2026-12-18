#pragma once

#include <QList>
#include <QMap>
#include <QObject>
#include <QSet>
#include <Termaster/Core/Processing/ProcessorCatalog.h>
#include <memory>
#include <optional>

class SettingsSchema;

/** Owning-thread unified factory and saved-definition catalog. Metadata contains no
 * executable callbacks. Prepared snapshots and live instances pin provider code.
 */
class ProcessorRegistry : public QObject, public ProcessorCatalog
{
    Q_OBJECT
public:
    struct Definition
    {
        QString     id;
        QString     title;
        QString     kind;
        QVariantMap source;
        QByteArray  settingsSchema;
        QVariantMap defaults;
        QVariantMap editor;
        QStringList references;
        QString     group;
        int         inputCount  = 1;
        int         outputCount = 1;
        QStringList inputNames;
        QStringList outputNames;
    };
    struct PropertyNode
    {
        QString     path;
        QString     type;
        QString     title;
        QByteArray  settingsSchema;
        QVariantMap inheritedConfiguration;
        QVariantMap configuration;
        QVariantMap editor;
    };
    struct ExecutionContext
    {
        QString id;
        QString directory;
    };
    /** Calling-thread context while constructing one independent execution tree. */
    static ExecutionContext currentExecution();
    class Prepared
    {
    public:
        QVariantMap       configuration() const;
        int               inputCount() const;
        int               outputCount() const;
        QStringList       inputNames() const;
        QStringList       outputNames() const;
        Processor::Limits limits() const;
        /** Live native objects from this registry lifetime on the calling thread, including retirements. */
        int activeInstancesOnCurrentThread() const;
        /** Pins executor startup through publication of all final catalog retirements. */
        std::shared_ptr<const void> retainExecution(QString* error = nullptr) const;
        /** Immutable snapshot: instantiate on its intended QObject owner thread.
         * Factory calls may use any thread; each call builds independent state without catalog access.
         */
        std::shared_ptr<Processor> instantiate(const QVariantMap& overrides = {},
                                               QString*           error     = nullptr,
                                               const QString&     directory = {}) const;

    private:
        friend class ProcessorRegistry;
        std::function<bool(const QVariantMap&, QString*)>                                              _validate;
        std::shared_ptr<const std::function<std::shared_ptr<Processor>(const QVariantMap&, QString*)>> _instantiate;
        QVariantMap                                                                                    _configuration;
        QStringList                                                                                    _paths;
        Processor::Limits                                                                              _limits;
        std::function<int()>                                 _activeInstancesOnCurrentThread;
        std::function<std::shared_ptr<const void>(QString*)> _retainExecution;
        bool                                                 _composite   = false;
        int                                                  _inputCount  = 1;
        int                                                  _outputCount = 1;
        QStringList                                          _inputNames;
        QStringList                                          _outputNames;
    };

    /** Provider-owned language services. The returned snapshot pins plugin code. */
    std::shared_ptr<const ProcessorCatalog::SourceTools> sourceTools(const QString& kind) const;
    QStringList                                          sourceKinds() const;
    QString                                              sourceKind(const QString& type) const;

    explicit ProcessorRegistry(QObject* parent = nullptr);
    ~ProcessorRegistry() override;
    Q_DISABLE_COPY_MOVE(ProcessorRegistry)

    void registerType(const QString& owner, Type type) override;
    bool unregisterType(const QString& owner, const QString& id, QString* error = nullptr) override;
    void registerProvider(const QString& owner, const QString& id, Provider provider) override;
    bool unregisterProvider(const QString& owner, const QString& id, QString* error = nullptr) override;
    bool canRemoveOwner(const QString& owner, QString* error = nullptr) const;
    bool removeOwner(const QString& owner, QString* error = nullptr);

    static std::optional<QList<Definition>> parseDefinitions(const QVariantMap& definitions, QString* error = nullptr);
    bool                                    validatePublication(const QString&           owner,
                                                                const QList<Definition>& definitions,
                                                                QString*                 error = nullptr) const;
    /** Validates a complete owner draft directly, retaining all publication checks while
     * parsing each definition and immutable settings descriptor only once per pass.
     * Does not publish entries, invoke factories or retain validation results.
     */
    bool validatePublicationDraft(const QString& owner, const QVariantMap& definitions, QString* error = nullptr) const;
    bool publishDefinitions(const QString& owner, const QList<Definition>& definitions, QString* error = nullptr);
    /** Independent catalog snapshot with bounded local definitions. The scope pins every
     * copied factory/provider owner until destruction. Prepared snapshots and live instances
     * retain their own leases after the scope is destroyed. Use on the registry's owning
     * thread; replaceSaved permits editor drafts to replace saved definitions only.
     */
    std::unique_ptr<ProcessorRegistry> scoped(const QVariantMap& definitions,
                                              QString*           error        = nullptr,
                                              bool               replaceSaved = false) const;

    std::optional<QVariantMap> resolveConfiguration(const QString&     id,
                                                    const QVariantMap& stored,
                                                    const QVariantMap& overrides,
                                                    QString*           error = nullptr) const;
    bool validateConfiguration(const QString& id, const QVariantMap& configuration, QString* error = nullptr) const;
    /** Metadata-only occurrence expansion, in input-to-output order. Root native/provider
     * entries use an empty path. Inherited values omit the supplied terminal overrides.
     * Calls inline source metadata tools under a temporary provider lease; never invokes
     * execution providers or factories. Saved descriptors do not require provider availability.
     * Expansion is limited to 256 nodes, depth 16 and 4 MiB of property metadata.
     */
    std::optional<QList<PropertyNode>> properties(const QString&     id,
                                                  const QVariantMap& storedConfiguration = {},
                                                  const QVariantMap& overrides           = {},
                                                  QString*           error               = nullptr) const;
    QList<Type>                        types() const;
    std::optional<Type>                type(const QString& id) const;
    std::shared_ptr<const Prepared>    prepare(const QString&           id,
                                               const QVariantMap&       configuration,
                                               const Processor::Limits& limits,
                                               QString*                 error = nullptr);
    std::shared_ptr<Processor>         create(const QString&           id,
                                              const QVariantMap&       configuration,
                                              const Processor::Limits& limits,
                                              QString*                 error = nullptr);

    /** Permanently rejects new instances and drains already released processor ownership on
     * the owning thread before Qt event-queue teardown. Release consumers first. Timeout
     * retains non-quiescent code pins instead of unloading or deleting active plugin code.
     */
    bool shutdown(int timeoutMs = 5000, QString* error = nullptr);

    Q_SIGNAL void changed();

private:
    using SchemaCache = QMap<QByteArray, std::shared_ptr<const SettingsSchema>>;

    struct Lifetime;
    struct Entry;
    struct ProviderEntry;
    std::shared_ptr<Lifetime> _lifetime;
    // Release pins after all maps holding copied executable callbacks have been destroyed.
    QList<std::shared_ptr<const void>>            _scopeLeases;
    QMap<QString, std::shared_ptr<Entry>>         _entries;
    QMap<QString, std::shared_ptr<ProviderEntry>> _providers;
    QList<std::shared_ptr<Entry>>                 _retired;
    QList<std::shared_ptr<ProviderEntry>>         _retiredProviders;

    static std::shared_ptr<Entry>           _definitionEntry(const QString&    owner,
                                                             const Definition& definition,
                                                             SchemaCache*      schemas = nullptr);
    static std::optional<QList<Definition>> _parseDefinitions(const QVariantMap&                     definitions,
                                                              const QString&                         owner,
                                                              QMap<QString, std::shared_ptr<Entry>>& entries,
                                                              QString*                               error);
    bool _validateGraph(const QMap<QString, std::shared_ptr<Entry>>& entries, QString* error) const;
    bool _available(const QString& id, QSet<QString>& visiting, QString* error) const;
    std::shared_ptr<const Prepared>   _prepare(const QString&           id,
                                               const QVariantMap&       configuration,
                                               const Processor::Limits& limits,
                                               QSet<QString>&           visiting,
                                               int                      depth,
                                               int&                     instances,
                                               QString*                 error);
    static std::shared_ptr<Processor> _create(const Type::Factory&        factory,
                                              const QVariantMap&          configuration,
                                              const Processor::Limits&    limits,
                                              std::shared_ptr<const void> lease,
                                              std::shared_ptr<Lifetime>   lifetime,
                                              int                         inputCount,
                                              int                         outputCount,
                                              QStringList                 inputNames,
                                              QStringList                 outputNames,
                                              QString*                    error);
};
