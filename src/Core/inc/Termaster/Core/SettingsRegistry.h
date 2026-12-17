#pragma once

#include <Termaster/Core/SettingsSchema.h>
#include <functional>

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

    struct Target
    {
        SettingsLayout::Scope scope;
        QString               terminalType;
        QString               selectedPage;
        /** Optional current discriminator selection, read only for variant rows. */
        std::function<QString(const Binding&, const SettingsSchema&)> variant;
    };

    struct Tree
    {
        SettingsLayout::Scope  scope = SettingsLayout::Scope::Application;
        QString                title;
        QString                selectedPage;
        QList<Category>        categories;
        QMap<QString, QString> searchText;
        QList<Diagnostic>      diagnostics;
    };

    struct Catalog
    {
        QMap<SettingsLayout::Scope, SettingsLayout::Window> windows;
        QList<Category>                                     categories;
        QList<Diagnostic>                                   diagnostics;

        /** Filter before ordering and indexing. No forms or live settings are required. */
        Tree project(const Target& target) const;
    };

    explicit SettingsRegistry(QString applicationOwner);
    void registerLayout(const QString& owner, const SettingsLayout& layout);
    void registerSchema(const QString& owner, std::shared_ptr<const SettingsSchema> schema, const Binding& grant);
    void removeSchema(const SettingsSchema* schema);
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
