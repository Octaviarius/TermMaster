#pragma once

#include <QByteArray>
#include <QFlags>
#include <QList>
#include <QMap>
#include <QString>

/** Navigation metadata independent of widget and storage lifetimes. */
class SettingsLayout
{
public:
    enum class Scope
    {
        Application = 1,
        Workspace   = 2,
        Session     = 4,
        Terminal    = 8
    };
    using Scopes = QFlags<Scope>;

    struct Anchor
    {
        QString before;
        QString after;
        bool    operator==(const Anchor&) const = default;
    };

    struct Category
    {
        QString id;
        QString title;
        QString icon;
        int     order = 0;
        Anchor  anchor;
    };

    struct Window
    {
        QString            title;
        QString            initial;
        bool               connectionForCurrentType = false;
        QMap<QString, int> categoryOrder;
    };

    explicit SettingsLayout(const QByteArray& descriptor);

    const QList<Category>&     categories() const;
    const QMap<Scope, Window>& windows() const;

private:
    QList<Category>     _categories;
    QMap<Scope, Window> _windows;
};
