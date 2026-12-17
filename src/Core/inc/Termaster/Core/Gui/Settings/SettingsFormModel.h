#pragma once
#include <QObject>
#include <QSet>
#include <Termaster/Core/SettingsOverlay.h>
#include <Termaster/Core/SettingsSchema.h>
#include <functional>

/** Draft configuration only. Apply updates the borrowed scope atomically without file I/O. */
class SettingsFormModel : public QObject
{
    Q_OBJECT
public:
    SettingsFormModel(std::shared_ptr<const SettingsSchema> schema, Settings::Node target, QObject* parent = nullptr);
    SettingsFormModel(std::shared_ptr<const SettingsSchema> schema, SettingsOverlay target, QObject* parent = nullptr);
    const SettingsSchema& schema() const;
    QVariant              value(const QString& key) const;
    bool                  contains(const QString& key) const;
    bool                  isActive(const QString& key) const;
    /** Active effective draft, with literal schema keys; inactive editor drafts remain private. */
    QVariantMap                  values() const;
    bool                         supportsInheritance() const;
    bool                         hasOverride(const QString& key) const;
    int                          inheritedDistance(const QString& key) const;
    void                         restoreDefaults();
    bool                         canReset(const QString& key) const;
    QVariant                     inheritedValue(const QString& key) const;
    void                         setValue(const QString& key, const QVariant& value);
    void                         removeValue(const QString& key);
    QList<SettingsSchema::Error> errors() const;
    bool                         isDirty() const;
    bool                         isValid() const;
    void                         reload();
    /** Refresh a clean draft when effective values, ownership or masked parents changed. */
    void          refreshIfChanged();
    bool          canApply(QString* error = nullptr);
    bool          apply(QString* error = nullptr);
    void          setInputError(const QString& key, const QString& error);
    Q_SIGNAL void fieldChanged(const QString& key);
    Q_SIGNAL void validationChanged();
    Q_SIGNAL void dirtyChanged(bool dirty);

private:
    std::shared_ptr<const SettingsSchema>                                 _schema;
    std::function<bool()>                                                 _valid;
    std::function<bool(const QString&)>                                   _contains;
    std::function<QVariant(const QString&)>                               _read;
    std::function<bool(const QVariantMap&, const QStringList&, QString*)> _patch;
    std::function<bool(const QString&)>                                   _hasInherited;
    std::function<bool(const QString&)>                                   _hasLocal;
    std::function<QVariant(const QString&)>                               _readInherited;
    std::function<int(const QString&)>                                    _distance;
    QSet<QString>                                                         _removed;
    QSet<QString>                                                         _local;
    QSet<QString>                                                         _originalLocal;
    bool                                                                  _supportsInheritance = false;
    QVariantMap                                                           _inherited;
    QVariantMap                                                           _original;
    QVariantMap                                                           _draft;
    QSet<QString>                                                         _edited;
    QHash<QString, QString>                                               _inputErrors;
    QList<SettingsSchema::Error>                                          _schemaErrors;
    QList<SettingsSchema::Error>                                          _errors;
    bool                                                                  _apply(QString* error, bool commit);
    void                                                                  _updateErrors();
    void                                                                  _reload(bool force);
    QVariantMap                                                           _current() const;
    void                                                                  _validate();
    void                                                                  _changed(const QString& key, bool wasDirty);
};
