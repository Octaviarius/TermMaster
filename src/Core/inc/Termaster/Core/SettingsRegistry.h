#pragma once

#include <Termaster/Core/SettingsSchema.h>

/** Host-owned metadata. Registration and resolution run on the host thread. */
class SettingsRegistry
{
public:
    /** Host-approved logical node, independent of presentation and of live storage. */
    struct Binding
    {
        QString owner;
        QString node;
    };

    struct Row
    {
        Binding                               binding;
        std::shared_ptr<const SettingsSchema> schema;
        QString                               key;
        SettingsLayout::Scopes                scopes;

        const SettingsSchema::Field& field() const;
    };

    struct Group
    {
        QString               owner;
        SettingsSchema::Group metadata;
        QList<Row>            rows;
    };

    struct Page
    {
        QString              owner;
        SettingsSchema::Page metadata;
        QList<Group>         groups;
    };

    struct Category
    {
        QString                  owner;
        SettingsLayout::Category metadata;
        QList<Page>              pages;
    };

    struct Diagnostic
    {
        QString owner;
        QString id;
        QString cause;
    };

    struct Catalog
    {
        QMap<SettingsLayout::Scope, SettingsLayout::Window> windows;
        QList<Category>                                     categories;
        QList<Diagnostic>                                   diagnostics;
    };

    explicit SettingsRegistry(QString applicationOwner);
    void registerLayout(const QString& owner, const SettingsLayout& layout);
    void registerSchema(const QString& owner, std::shared_ptr<const SettingsSchema> schema, const Binding& grant);
    void removeOwner(const QString& owner);

    /** Re-resolve against the current providers. Snapshots retain their immutable schemas. */
    Catalog resolve() const;

private:
    struct Contribution
    {
        Binding                               binding;
        std::shared_ptr<const SettingsSchema> schema;

        QString pageId() const;
    };

    QString                                             _applicationOwner;
    QMap<SettingsLayout::Scope, SettingsLayout::Window> _windows;
    QMap<QString, Category>                             _categories;
    QList<Contribution>                                 _contributions;
};
