#include <QSet>
#include <Termaster/Core/SettingsRegistry.h>
#include <algorithm>
#include <stdexcept>

namespace
{
using Scopes = SettingsLayout::Scopes;

void reject(const QString& owner, const QString& id, const QString& reason)
{
    throw std::invalid_argument((owner + " / " + id + ": " + reason).toStdString());
}

bool validNode(const QString& node)
{
    if (node.trimmed().isEmpty() || node.contains(QChar::Null))
    {
        return false;
    }
    for (const auto& part : node.split('/'))
    {
        if (part.isEmpty() || part == "." || part == "..")
        {
            return false;
        }
    }
    return true;
}

bool withinScopes(const SettingsSchema& schema, Scopes allowed)
{
    const auto scopes = schema.page()->scopes;
    if (scopes && !allowed.testFlags(scopes))
    {
        return false;
    }
    return std::all_of(schema.fields().cbegin(), schema.fields().cend(), [allowed](const auto& field) {
        return !field.scopes || allowed.testFlags(field.scopes);
    });
}
} // namespace

const SettingsSchema::Field& SettingsRegistry::Row::field() const
{
    return *schema->field(key);
}

SettingsRegistry::SettingsRegistry(QString applicationOwner) : _applicationOwner(std::move(applicationOwner))
{
    if (_applicationOwner.trimmed().isEmpty())
    {
        throw std::invalid_argument("Application owner is required");
    }
}

void SettingsRegistry::registerLayout(const QString& owner, const SettingsLayout& layout)
{
    if (owner.trimmed().isEmpty() || (!layout.windows().isEmpty() && owner != _applicationOwner))
    {
        reject(owner, "windows", "Only the application may declare windows");
    }
    for (const auto& category : layout.categories())
    {
        if (_categories.contains(category.id))
        {
            reject(owner, category.id, "Duplicate category");
        }
    }
    for (auto scope : layout.windows().keys())
    {
        if (_windows.contains(scope))
        {
            reject(owner, layout.windows().value(scope).title, "Duplicate window");
        }
    }

    _windows.insert(layout.windows());
    for (const auto& category : layout.categories())
    {
        _categories.insert(category.id, {owner, category, {}});
    }
}

void SettingsRegistry::registerSchema(const QString&                        owner,
                                      std::shared_ptr<const SettingsSchema> schema,
                                      const Binding&                        grant)
{
    if (!schema || !schema->page())
    {
        reject(owner, "x-page", "Expected a page declaration or extension");
    }
    Contribution incoming {grant, std::move(schema)};
    const auto   id = incoming.pageId();
    if (owner.trimmed().isEmpty() || grant.owner != owner || !validNode(grant.node))
    {
        reject(owner, id, "Invalid binding grant");
    }

    QSet<QString>          groups;
    QSet<QString>          fields;
    QMap<QString, QString> paths;
    for (const auto& existing : _contributions)
    {
        if (existing.pageId() == id)
        {
            if (!incoming.schema->page()->id.isEmpty() && !existing.schema->page()->id.isEmpty())
            {
                reject(owner, id, "Duplicate page");
            }
            for (const auto& group : existing.schema->groups())
            {
                groups.insert(group.id);
            }
            if (existing.binding.owner == owner)
            {
                for (const auto& field : existing.schema->fields())
                {
                    fields.insert(field.key);
                }
            }
        }
        for (const auto& field : existing.schema->fields())
        {
            const auto path = existing.binding.node + '/' + field.settingsPath;
            paths.insert(path, existing.binding.owner);
        }
    }

    for (const auto& group : incoming.schema->groups())
    {
        if (groups.contains(group.id))
        {
            reject(owner, id + "/" + group.id, "Duplicate group");
        }
    }
    for (const auto& field : incoming.schema->fields())
    {
        const auto path = grant.node + '/' + field.settingsPath;
        if (fields.contains(field.key))
        {
            reject(owner, id + "/" + field.key, "Duplicate owner field");
        }
        const auto prefix = path + '/';
        const auto child  = paths.lowerBound(prefix);
        if (paths.contains(path) || (child != paths.cend() && child.key().startsWith(prefix)))
        {
            reject(owner, path, "Overlapping settings path");
        }
        for (auto pos = path.indexOf('/'); pos >= 0; pos = path.indexOf('/', pos + 1))
        {
            if (paths.contains(path.left(pos)))
            {
                reject(owner, path, "Overlapping settings path");
            }
        }
    }
    _contributions.append(std::move(incoming));
}

void SettingsRegistry::removeOwner(const QString& owner)
{
    if (owner == _applicationOwner)
    {
        _windows.clear();
    }
    _categories.removeIf([&](auto it) { return it.value().owner == owner; });
    _contributions.removeIf([&](const Contribution& entry) { return entry.binding.owner == owner; });
}

SettingsRegistry::Catalog SettingsRegistry::resolve() const
{
    Catalog result;
    result.windows                                       = _windows;
    auto                                      categories = _categories;
    QMap<QString, QList<const Contribution*>> byPage;
    for (const auto& entry : _contributions)
    {
        byPage[entry.pageId()].append(&entry);
    }

    for (auto it = byPage.cbegin(); it != byPage.cend(); ++it)
    {
        auto       entries     = it.value();
        const auto declaration = std::find_if(entries.cbegin(), entries.cend(), [](const auto* entry) {
            return !entry->schema->page()->id.isEmpty();
        });
        if (declaration == entries.cend())
        {
            for (const auto* entry : entries)
            {
                result.diagnostics.append({entry->binding.owner, it.key(), "Missing target page"});
            }
            continue;
        }

        const auto* base = *declaration;
        Page        page {base->binding.owner, *base->schema->page(), {}};
        auto        category = categories.find(page.metadata.category);
        if (category == categories.end())
        {
            result.diagnostics.append({page.owner, page.metadata.id, "Missing category " + page.metadata.category});
            continue;
        }

        entries.removeIf([&](const Contribution* entry) {
            if (withinScopes(*entry->schema, page.metadata.scopes))
            {
                return false;
            }
            result.diagnostics.append({entry->binding.owner, it.key(), "Scopes exceed target"});
            return true;
        });

        // Removing a contribution may also withdraw insertion points used by another.
        QMap<QString, Group> groups;
        for (const auto* entry : entries)
        {
            for (const auto& group : entry->schema->groups())
            {
                groups.insert(group.id, {entry->binding.owner, group, {}});
            }
        }
        const auto missingGroup = [&](const Contribution* entry) {
            for (const auto& field : entry->schema->fields())
            {
                if (!field.group.isEmpty() && !groups.contains(field.group))
                {
                    result.diagnostics.append({entry->binding.owner, it.key(), "Missing group " + field.group});
                    for (const auto& group : entry->schema->groups())
                    {
                        groups.remove(group.id);
                    }
                    return true;
                }
            }
            return false;
        };
        while (entries.removeIf(missingGroup) > 0)
        {
            // Repeat until all remaining references resolve.
            if (!entries.contains(base))
            {
                break;
            }
        }

        if (!entries.contains(base))
        {
            continue;
        }
        for (const auto* entry : entries)
        {
            auto scopes = entry->schema->page()->scopes;
            if (!scopes)
            {
                scopes = page.metadata.scopes;
            }
            for (const auto& field : entry->schema->fields())
            {
                if (field.group.isEmpty() && !groups.contains(QString()))
                {
                    groups.insert(QString(),
                                  {
                                      page.owner,
                                      {{}, "Settings", 0, {}},
                                      {}
                    });
                }
                groups[field.group].rows.append(
                    {entry->binding, entry->schema, field.key, field.scopes ? field.scopes : scopes});
            }
        }
        page.groups = groups.values();
        category->pages.append(std::move(page));
    }
    result.categories = categories.values();
    return result;
}

QString SettingsRegistry::Contribution::pageId() const
{
    const auto& page = *schema->page();
    return page.id.isEmpty() ? page.target : page.id;
}
