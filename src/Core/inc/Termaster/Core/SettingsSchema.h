#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <Termaster/Core/SettingsLayout.h>
#include <memory>

/** Immutable, validated Draft 7 descriptor for a generated settings form. */
class SettingsSchema
{
public:
    struct Page
    {
        QString                id;
        QString                target;
        QString                title;
        QString                category;
        QString                icon;
        QString                terminalType;
        SettingsLayout::Scopes scopes;
        int                    order = 0;
        SettingsLayout::Anchor anchor;
    };

    struct Field
    {
        QString key;
        QString settingsPath;
        QString type;
        QString title;
        QString description;
        QString widget;
        QString group;
        QString searchText;
        /** Empty for common fields; otherwise the string discriminator values that own this field. */
        QStringList            variants;
        int                    order      = 0;
        bool                   required   = false;
        bool                   readOnly   = false;
        bool                   hasDefault = false;
        QVariant               defaultValue;
        QVariantMap            definition;
        QVariantMap            presentation;
        SettingsLayout::Scopes scopes;
        SettingsLayout::Anchor anchor;
    };
    struct Group
    {
        QString                id;
        QString                title;
        int                    order = 0;
        SettingsLayout::Anchor anchor;
    };
    struct Error
    {
        QString path;
        QString message;
    };

    explicit SettingsSchema(const QByteArray& yamlDescriptor);
    ~SettingsSchema();
    /** Project scope-restricted properties before validation or draft creation. */
    static std::shared_ptr<const SettingsSchema> forScope(std::shared_ptr<const SettingsSchema> schema,
                                                          SettingsLayout::Scope                 scope);
    Q_DISABLE_COPY_MOVE(SettingsSchema)

    /** Null for standalone forms. Empty extension scopes inherit from the target. */
    const Page*         page() const;
    const QList<Field>& fields() const;
    const Field*        field(const QString& key) const;
    const QList<Group>& groups() const;
    /** Empty for a flat form. Discriminator values are required, unique strings. */
    QString discriminator() const;
    bool    isActive(const QString& key, const QVariantMap& document) const;
    /** Removes only recognized inactive fields; unknown document keys are retained. */
    QVariantMap activeValues(const QVariantMap& document) const;
    /** Seeds missing defaults, including the selector, then removes inactive fields. */
    QVariantMap withDefaults(const QVariantMap& document = {}) const;
    /** Root auxiliary widget hint and its presentation options; neither is persisted. */
    QString      widget() const;
    QVariantMap  presentation() const;
    QList<Error> validate(const QVariantMap& document) const;
    /** Parses one bounded YAML value, preserving quoted strings and numeric types. */
    static QVariant   parseValue(const QByteArray& yaml);
    static QByteArray serializeValue(const QVariant& value);

private:
    struct Data;
    std::unique_ptr<Data> _data;
};
