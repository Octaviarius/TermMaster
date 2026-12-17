#include <QSet>
#include <Termaster/Core/SettingsRegistry.h>
#include <algorithm>
#include <set>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>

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

struct Placement
{
    QString                owner;
    QString                id;
    int                    order;
    SettingsLayout::Anchor anchor;
};

using Diagnostics = QList<SettingsRegistry::Diagnostic>;

/** Each item declares at most one anchor. A directed cycle therefore uses
 * every member's own anchor, all before or all after. Walk those chains
 * iteratively so a long chain cannot exhaust the call stack. */
void discardCycles(const QList<Placement>& items, QList<qsizetype>& links, Diagnostics& diagnostics)
{
    QList<bool> visited(items.size(), false);
    for (qsizetype start = 0; start < items.size(); ++start)
    {
        if (visited[start])
        {
            continue;
        }
        QList<qsizetype> chain;
        auto             at     = start;
        const bool       before = items[start].anchor.after.isEmpty();
        while (at >= 0 && !visited[at] && items[at].anchor.after.isEmpty() == before)
        {
            visited[at] = true;
            chain.append(at);
            at = links[at];
        }
        const auto cycle = chain.indexOf(at);
        if (cycle >= 0)
        {
            for (auto i = cycle; i < chain.size(); ++i)
            {
                const auto index = chain[i];
                diagnostics.append({items[index].owner, items[index].id, "Cyclic sibling position"});
                links[index] = -1;
            }
        }
    }
}

template <class T, class Describe>
void orderSiblings(QList<T>& siblings, Diagnostics& diagnostics, Describe describe)
{
    QList<Placement>          items;
    QHash<QString, qsizetype> indices;
    for (const auto& sibling : std::as_const(siblings))
    {
        auto item          = describe(sibling);
        // A literal field key may itself contain a slash. Never resolve a
        // collision between a literal and a qualified key by load order.
        const auto addName = [&](const QString& name) {
            indices.insert(name, indices.contains(name) ? -1 : items.size());
        };
        addName(item.id);
        if constexpr (std::is_same_v<T, SettingsRegistry::Row>)
        {
            addName(item.owner + "/" + item.id);
        }
        items.append(std::move(item));
    }

    QList<qsizetype> links;
    for (const auto& item : std::as_const(items))
    {
        const auto& anchor = item.anchor.before.isEmpty() ? item.anchor.after : item.anchor.before;
        links.append(anchor.isEmpty() ? -1 : indices.value(anchor, -1));
    }
    discardCycles(items, links, diagnostics);

    QList<QList<qsizetype>> next(items.size());
    QList<qsizetype>        incoming(items.size(), 0);
    for (qsizetype i = 0; i < items.size(); ++i)
    {
        if (links[i] < 0)
        {
            continue;
        }
        const bool before = !items[i].anchor.before.isEmpty();
        const auto from   = before ? i : links[i];
        const auto to     = before ? links[i] : i;
        next[from].append(to);
        ++incoming[to];
    }

    auto earlier = [&](qsizetype a, qsizetype b) {
        const auto& left  = items.at(a);
        const auto& right = items.at(b);
        return std::tie(left.order, left.owner, left.id) < std::tie(right.order, right.owner, right.id);
    };
    std::set<qsizetype, decltype(earlier)> ready(earlier);
    for (qsizetype i = 0; i < items.size(); ++i)
    {
        if (!incoming[i])
        {
            ready.insert(i);
        }
    }

    QList<T> sorted;
    sorted.reserve(items.size());
    while (!ready.empty())
    {
        const auto index = *ready.begin();
        ready.erase(ready.begin());
        sorted.append(std::move(siblings[index]));
        for (const auto child : std::as_const(next[index]))
        {
            if (--incoming[child] == 0)
            {
                ready.insert(child);
            }
        }
    }
    siblings.swap(sorted);
}

bool available(const SettingsRegistry::Row& row, const SettingsRegistry::Target& target)
{
    if (!row.scopes.testFlag(target.scope))
    {
        return false;
    }
    const auto& variants = row.field().variants;
    if (variants.isEmpty())
    {
        return true;
    }
    const auto* selector  = row.schema->field(row.schema->discriminator());
    const auto  selection = target.variant ? target.variant(row.binding, *row.schema) :
                                             selector->defaultValue.toString();
    return variants.contains(selection);
}

} // namespace

const SettingsSchema::Field& SettingsRegistry::Row::field() const
{
    return *schema->field(key);
}

SettingsRegistry::Tree SettingsRegistry::Catalog::project(const Target& target) const
{
    const auto window = windows.constFind(target.scope);
    if (window == windows.cend())
    {
        throw std::invalid_argument("No settings window registered for scope");
    }

    Tree tree;
    tree.scope       = target.scope;
    tree.title       = window->title;
    tree.diagnostics = diagnostics;
    for (auto category : categories)
    {
        category.metadata.order = window->categoryOrder.value(category.metadata.id, category.metadata.order);
        for (auto& page : category.pages)
        {
            const auto& type = page.metadata.terminalType;
            if (!page.metadata.scopes.testFlag(target.scope)
                || (target.scope == SettingsLayout::Scope::Terminal && !type.isEmpty() && type != target.terminalType))
            {
                page.groups.clear();
                continue;
            }

            for (auto& group : page.groups)
            {
                group.rows.removeIf([&](const Row& row) { return !available(row, target); });
                orderSiblings(group.rows, tree.diagnostics, [](const Row& row) {
                    return Placement {row.binding.owner, row.key, row.field().order, row.field().anchor};
                });
            }
            page.groups.removeIf([](const Group& group) { return group.rows.isEmpty(); });
            orderSiblings(page.groups, tree.diagnostics, [](const Group& group) {
                return Placement {group.owner, group.metadata.id, group.metadata.order, group.metadata.anchor};
            });
        }
        category.pages.removeIf([](const Page& page) { return page.groups.isEmpty(); });

        if (!category.pages.isEmpty())
        {
            orderSiblings(category.pages, tree.diagnostics, [](const Page& page) {
                return Placement {page.owner, page.metadata.id, page.metadata.order, page.metadata.anchor};
            });
            tree.categories.append(std::move(category));
        }
    }
    orderSiblings(tree.categories, tree.diagnostics, [](const Category& category) {
        return Placement {category.owner, category.metadata.id, category.metadata.order, category.metadata.anchor};
    });

    auto initial = window->initial;
    for (const auto& category : std::as_const(tree.categories))
    {
        for (const auto& page : category.pages)
        {
            if (window->connectionForCurrentType && initial.isEmpty() && category.metadata.id == "connections"
                && !target.terminalType.isEmpty() && page.metadata.terminalType == target.terminalType)
            {
                initial = page.metadata.id;
            }
            QStringList terms {category.metadata.title, page.metadata.title};
            for (const auto& group : page.groups)
            {
                terms.append(group.metadata.title);
                for (const auto& row : group.rows)
                {
                    terms.append(row.field().searchText);
                }
            }
            tree.searchText.insert(page.metadata.id, terms.join('\n'));
        }
    }

    if (tree.searchText.contains(target.selectedPage))
    {
        tree.selectedPage = target.selectedPage;
    }
    else if (tree.searchText.contains(initial))
    {
        tree.selectedPage = initial;
    }
    else if (!tree.categories.isEmpty())
    {
        tree.selectedPage = tree.categories.first().pages.first().metadata.id;
    }
    return tree;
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

void SettingsRegistry::removeSchema(const SettingsSchema* schema)
{
    _contributions.removeIf([schema](const Contribution& entry) { return entry.schema.get() == schema; });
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
