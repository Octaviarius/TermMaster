#include <QRegularExpression>
#include <QThread>
#include <Termaster/Core/ActionLayouts.h>
#include <Termaster/Core/CommandRegistry.h>
#include <algorithm>
#include <stdexcept>
ActionLayouts::ActionLayouts(CommandRegistry& commands, QObject* parent) : QObject(parent), _commands(&commands)
{
    connect(&commands, &CommandRegistry::commandAdded, this, &ActionLayouts::changed);
    connect(&commands, &CommandRegistry::commandRemoved, this, &ActionLayouts::release);
}
void ActionLayouts::define(const QString& target, const QVariantList& groups)
{
    auto composed = groups;
    for (auto it = _placements.cbegin(); it != _placements.cend(); ++it)
    {
        if (it.value().first != target)
        {
            continue;
        }
        for (auto& item : composed)
        {
            auto g = item.toMap();
            if (g.value("id").toString() != _placementGroups.value(it.key()))
            {
                continue;
            }
            auto actions = g.value("actions").toList();
            for (const auto& id : it.value().second)
            {
                if (!actions.contains(QVariant(id)))
                {
                    actions.append(id);
                }
            }
            g["actions"] = actions;
            item         = g;
        }
    }
    const bool defined  = _defaults.contains(target);
    const auto previous = _defaults.value(target);
    if (_defaults.contains(target) && previous == composed)
    {
        return;
    }
    _defaults.insert(target, composed);
    const auto error = validate(target,
                                QVariantMap {
                                    {"groups", composed}
    });
    if (!error.isEmpty())
    {
        if (defined)
        {
            _defaults[target] = previous;
        }
        else
        {
            _defaults.remove(target);
        }
        throw std::invalid_argument(error.toStdString());
    }
    for (const auto& group : groups)
    {
        for (const auto& id : group.toMap().value("actions").toList())
        {
            allow(target, id.toString());
        }
    }
    emit changed();
}
void ActionLayouts::allow(const QString& target, const QString& id)
{
    if (_allowed.value(target).contains(id))
    {
        return;
    }
    _allowed[target].insert(id);
    emit changed();
}
QStringList ActionLayouts::commands(const QString& target) const
{
    QStringList result;
    if (!_commands || !_defaults.contains(target))
    {
        return result;
    }
    for (auto* command : _commands->commands())
    {
        const auto id = command->name();
        if (_allowed.value(target).contains(id))
        {
            result.append(id);
        }
    }
    return result;
}
QVariantList ActionLayouts::defaults(const QString& target) const
{
    return _defaults.value(target);
}
QVariantList ActionLayouts::resolve(const QString& target, const QVariant& value) const
{
    if (!value.isValid() || value.toMap().isEmpty() || !validate(target, value).isEmpty())
    {
        return defaults(target);
    }
    auto groups = value.toMap().value("groups").toList();
    for (const auto& entry : defaults(target))
    {
        const auto system = entry.toMap();
        const auto id     = system.value("id");
        auto       match  = std::find_if(groups.begin(), groups.end(), [&id](const QVariant& g) {
            return g.toMap().value("id") == id;
        });
        if (match == groups.end())
        {
            continue;
        }
        auto group = match->toMap();
        if (!group.contains("title") && system.contains("title"))
        {
            group.insert("title", system.value("title"));
        }
        *match = group;
    }
    return groups;
}
QString ActionLayouts::validate(const QString& target, const QVariant& value) const
{
    if (!_defaults.contains(target))
    {
        return "Unknown layout target: " + target;
    }
    if (!value.isValid())
    {
        return {};
    }
    if (value.metaType().id() != QMetaType::QVariantMap)
    {
        return "Layout must be a map";
    }
    const auto map = value.toMap();
    if (map.isEmpty())
    {
        return {};
    }
    if (!map.contains("groups") || map.value("groups").metaType().id() != QMetaType::QVariantList)
    {
        return "Layout groups must be a list";
    }
    const auto groups = map.value("groups").toList();
    if (groups.size() > 256)
    {
        return "Too many groups";
    }
    QSet<QString> system;
    for (const auto& group : _defaults.value(target))
    {
        system.insert(group.toMap().value("id").toString());
    }
    QSet<QString>                   seen;
    QSet<QString>                   actions;
    QSet<QString>                   titles;
    static const QRegularExpression custom(
        "^user\\.[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$");
    static const QRegularExpression command("^[A-Za-z0-9][A-Za-z0-9_.-]{0,127}$");
    for (const auto& item : groups)
    {
        if (item.metaType().id() != QMetaType::QVariantMap)
        {
            return "Group must be a map";
        }
        const auto group = item.toMap();
        const auto id    = group.value("id").toString();
        if (group.value("id").metaType().id() != QMetaType::QString || id.isEmpty() || seen.contains(id)
            || (!system.contains(id) && !custom.match(id).hasMatch()))
        {
            return "Invalid or duplicate group: " + id;
        }
        seen.insert(id);
        if (group.contains("title"))
        {
            if (group.value("title").metaType().id() != QMetaType::QString)
            {
                return "Invalid group title: " + id;
            }
            const auto title = group.value("title").toString().trimmed();
            if (title.isEmpty() || title.size() > 256 || titles.contains(title.toCaseFolded()))
            {
                return "Blank or duplicate group title: " + id;
            }
            titles.insert(title.toCaseFolded());
        }
        else if (!system.contains(id))
        {
            return "Custom group requires a title: " + id;
        }
        if (group.contains("hidden") && group.value("hidden").metaType().id() != QMetaType::Bool)
        {
            return "Invalid hidden flag: " + id;
        }
        if (group.value("actions").metaType().id() != QMetaType::QVariantList)
        {
            return "Group actions must be a list: " + id;
        }
        for (const auto& action : group.value("actions").toList())
        {
            const auto name = action.toString();
            if (action.metaType().id() != QMetaType::QString || !command.match(name).hasMatch()
                || actions.contains(name))
            {
                return "Invalid or duplicate command: " + name;
            }
            actions.insert(name);
            if (actions.size() > 256)
            {
                return "Too many command placements";
            }
        }
    }
    return {};
}
void ActionLayouts::claim(const QString& id, const QString& owner)
{
    if (owner.isEmpty() || _owners.contains(id))
    {
        throw std::invalid_argument("Invalid command owner: " + id.toStdString());
    }
    _owners.insert(id, owner);
    emit changed();
}
void ActionLayouts::release(const QString& id)
{
    const auto tokens = _placements.keys();
    for (auto token : tokens)
    {
        if (!_placements.value(token).second.contains(id))
        {
            continue;
        }
        const auto group     = _placementGroups.value(token);
        auto       placement = _placements[token];
        auto       remaining = placement.second;
        remaining.removeAll(id);
        _placements[token].second = QStringList {id};
        _revoke(token);
        if (!remaining.isEmpty())
        {
            _placements.insert(token, {placement.first, remaining});
            _placementGroups.insert(token, group);
        }
    }
    _owners.remove(id);
    emit changed();
}
ActionLayouts::Handle ActionLayouts::contribute(const QString& target, const QString& group, const QStringList& ids)
{
    if (QThread::currentThread() != thread())
    {
        throw std::logic_error("Contribution requires GUI thread");
    }
    auto          groups = defaults(target);
    int           index  = -1;
    QSet<QString> existing;
    for (int i = 0; i < groups.size(); ++i)
    {
        const auto g = groups[i].toMap();
        if (g.value("id").toString() == group)
        {
            index = i;
        }
        for (const auto& id : g.value("actions").toList())
        {
            existing.insert(id.toString());
        }
    }
    if (index < 0 || ids.isEmpty())
    {
        throw std::invalid_argument((target + "/" + group + ": unknown destination or empty batch").toStdString());
    }
    QString owner;
    for (const auto& id : ids)
    {
        if (!_owners.contains(id) || !commands(target).contains(id) || existing.contains(id)
            || (!owner.isEmpty() && owner != _owners.value(id)))
        {
            throw std::invalid_argument((target + "/" + group + ": invalid contribution " + id).toStdString());
        }
        owner = _owners.value(id);
        existing.insert(id);
    }
    auto g       = groups[index].toMap();
    auto actions = g.value("actions").toList();
    for (const auto& id : ids)
    {
        actions.append(QString(id.constData(), id.size()));
    }
    g.insert("actions", actions);
    groups[index]    = g;
    const auto error = validate(target,
                                QVariantMap {
                                    {"groups", groups}
    });
    if (!error.isEmpty())
    {
        throw std::invalid_argument(error.toStdString());
    }
    const auto              token = ++_next;
    QPointer<ActionLayouts> self(this);
    Handle                  handle(new quint64(token), [self, token](void* p) {
        delete static_cast<quint64*>(p);
        if (self)
        {
            self->_revoke(token);
        }
    });
    QStringList             retained;
    for (const auto& id : ids)
    {
        retained.append(QString(id.constData(), id.size()));
    }
    _placements.insert(token, {QString(target.constData(), target.size()), retained});
    _placementGroups.insert(token, QString(group.constData(), group.size()));
    _defaults[target] = groups;
    emit changed();
    return handle;
}
void ActionLayouts::_revoke(quint64 token)
{
    if (!_placements.contains(token))
    {
        return;
    }
    _placementGroups.remove(token);
    const auto placement = _placements.take(token);
    auto&      groups    = _defaults[placement.first];
    for (auto& item : groups)
    {
        auto group   = item.toMap();
        auto actions = group.value("actions").toList();
        for (const auto& id : placement.second)
        {
            actions.removeAll(QVariant(id));
        }
        group["actions"] = actions;
        item             = group;
    }
    emit changed();
}

QString ActionLayouts::owner(const QString& id) const
{
    return _owners.value(id);
}
