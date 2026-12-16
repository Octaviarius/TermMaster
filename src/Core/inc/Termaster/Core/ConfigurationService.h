#pragma once

#include <QHash>
#include <QSet>
#include <Termaster/Core/Settings.h>

class SettingsOverlay;
class SettingsSchema;

/** One live scope on the Settings owner thread. Only value snapshots may cross threads. */
class ConfigurationService final : public QObject
{
    Q_OBJECT

public:
    /** A null pointer denotes absence. An invalid QVariant denotes an explicit YAML null. */
    using Block = std::shared_ptr<const QVariant>;

    struct Inspection
    {
        std::optional<QVariant> local;
        std::optional<QVariant> inherited;
        std::optional<QVariant> effective;
        /** Zero for this scope, one for its parent, negative if missing. */
        int distance = -1;
    };

    /** A context-bound read slot. Expired contexts read as absent. */
    class Key
    {
    public:
        QVariant value(const QVariant& fallback = {}) const;
        template <typename T>
        T get(const T& fallback = {}) const
        {
            return value(QVariant::fromValue(fallback)).template value<T>();
        }

    private:
        friend class ConfigurationService;
        std::weak_ptr<const std::optional<QVariant>> _slot;
    };

    Key        bind(const QString& path);
    Inspection inspect(const QString& path) const;
    Block      group(const QString& name) const;
    quint64    revision(const QString& name) const;
    /** Project only applicable fields, without retaining a plugin or its schema. */
    QVariantMap document(const std::shared_ptr<const SettingsSchema>& schema) const;
    /** Empty groups requests the complete plugin callback document, including unknown fields. */
    QVariantMap snapshot(const std::shared_ptr<const SettingsSchema>& schema, const QStringList& groups = {}) const;
    /** Insert or erase a schema field in a detached document. */
    static void patchField(QVariantMap& values, const QString& path, const std::optional<QVariant>& value);

    Q_SIGNAL void changed(const QStringList& paths);

private:
    friend class SettingsOverlay;
    struct Entry
    {
        Block   local;
        Block   block;
        quint64 revision = 0;
        bool    pinned   = false;
    };

    struct Projection
    {
        std::weak_ptr<const SettingsSchema> schema;
        QSet<QString>                       groups;
        QVariantMap                         values;
        QVariantMap                         document;
    };

    mutable std::optional<Projection>  _projection;
    mutable std::optional<QVariantMap> _source;

    Settings::Node                                           _local;
    std::shared_ptr<ConfigurationService>                    _parent;
    QString                                                  _prefix;
    bool                                                     _valid    = false;
    mutable quint64                                          _sequence = 0;
    mutable QHash<QString, Entry>                            _groups;
    QHash<QString, std::shared_ptr<std::optional<QVariant>>> _slots;
    QHash<QString, std::optional<QVariant>>                  _pending;

    explicit ConfigurationService(Settings::Node                        local,
                                  std::shared_ptr<ConfigurationService> parent = {},
                                  QString                               prefix = {});
    const Projection&       _project(const std::shared_ptr<const SettingsSchema>& schema) const;
    static bool             _validKey(const QString& path);
    Block                   _block(const QString& name, bool pin) const;
    Block                   _readLocal(const QString& name) const;
    Block                   _resolve(const QString& name, const Block& local, bool pin) const;
    std::optional<QVariant> _find(const QString& path, bool pin = false) const;
    std::optional<QVariant> _inherited(const QString& path, bool pin = false) const;
    bool                    _mapping(const QString& path) const;
    QVariantMap             _values() const;
    void                    _commit(const QStringList& paths);
    void                    _refresh(QSet<QString> groups, bool all, bool localChange = true);
    void                    _updateSlots(const QSet<QString>& groups);
    void                    _notify();
    Q_SIGNAL void           _refreshed(const QSet<QString>& groups, bool all);
};
