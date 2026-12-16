#include <Termaster/Core/ConfigurationService.h>
#include <Termaster/Core/SettingsSchema.h>
#include <utility>

namespace
{
QVariantMap merge(QVariantMap base, const QVariantMap& overrides)
{
    for (auto it = overrides.cbegin(); it != overrides.cend(); ++it)
    {
        const auto lower = base.value(it.key());
        if (it.value().typeId() == QMetaType::QVariantMap && lower.typeId() == QMetaType::QVariantMap)
        {
            base.insert(it.key(), merge(lower.toMap(), it.value().toMap()));
        }
        else
        {
            base.insert(it.key(), it.value());
        }
    }
    return base;
}

bool sameValue(const QVariant& a, const QVariant& b)
{
    if (a.typeId() != b.typeId())
    {
        return false;
    }
    if (a.typeId() == QMetaType::QVariantMap)
    {
        const auto left  = a.toMap();
        const auto right = b.toMap();
        if (left.keys() != right.keys())
        {
            return false;
        }
        for (auto it = left.cbegin(); it != left.cend(); ++it)
        {
            if (!sameValue(it.value(), right.value(it.key())))
            {
                return false;
            }
        }
        return true;
    }
    if (a.typeId() == QMetaType::QVariantList)
    {
        const auto left  = a.toList();
        const auto right = b.toList();
        if (left.size() != right.size())
        {
            return false;
        }
        for (qsizetype i = 0; i < left.size(); ++i)
        {
            if (!sameValue(left[i], right[i]))
            {
                return false;
            }
        }
        return true;
    }
    return a == b;
}

bool equal(const std::optional<QVariant>& left, const std::optional<QVariant>& right)
{
    return left.has_value() == right.has_value() && (!left || sameValue(*left, *right));
}

void patch(QVariantMap& map, const QStringList& parts, qsizetype index, const std::optional<QVariant>& value)
{
    const auto& key = parts.at(index);
    if (index + 1 == parts.size())
    {
        if (value)
        {
            map.insert(key, *value);
        }
        else
        {
            map.remove(key);
        }
        return;
    }

    if (!value && map.value(key).typeId() != QMetaType::QVariantMap)
    {
        return;
    }
    auto child = map.value(key).toMap();
    patch(child, parts, index + 1, value);
    if (!value && child.isEmpty())
    {
        map.remove(key);
    }
    else
    {
        map.insert(key, child);
    }
}

QString first(const QString& path)
{
    return path.left(path.indexOf('/'));
}
} // namespace

bool ConfigurationService::_validKey(const QString& key)
{
    if (key.isEmpty() || key.count('/') >= 64 || key.contains(QChar::Null))
    {
        return false;
    }
    for (const auto& part : key.split('/'))
    {
        if (part.isEmpty() || part == "." || part == "..")
        {
            return false;
        }
    }
    return true;
}

ConfigurationService::ConfigurationService(Settings::Node                        local,
                                           std::shared_ptr<ConfigurationService> parent,
                                           QString                               prefix) :
    _local(std::move(local)), _parent(std::move(parent)), _prefix(std::move(prefix))
{
    if (auto* owner = _local._owner())
    {
        connect(owner, &Settings::_committed, this, &ConfigurationService::_commit);
        connect(owner, &QObject::destroyed, this, [this] { _refresh({}, true); });
    }
    if (_parent)
    {
        connect(_parent.get(), &ConfigurationService::_refreshed, this, [this](const QSet<QString>& groups, bool all) {
            if (_prefix.isEmpty())
            {
                _refresh(groups, all, false);
            }
            else if (all || groups.contains(first(_prefix)))
            {
                _refresh({}, true, false);
            }
        });
    }

    _refresh({}, true);
}

QVariant ConfigurationService::Key::value(const QVariant& fallback) const
{
    const auto slot = _slot.lock();
    return slot ? slot->value_or(fallback) : fallback;
}

ConfigurationService::Key ConfigurationService::bind(const QString& path)
{
    Key key;
    if (!_validKey(path))
    {
        return key;
    }

    auto& slot = _slots[path];
    if (!slot)
    {
        slot = std::make_shared<std::optional<QVariant>>(_find(path, true));
    }
    key._slot = slot;
    return key;
}

ConfigurationService::Inspection ConfigurationService::inspect(const QString& path) const
{
    Inspection result;
    if (!_valid || !_validKey(path))
    {
        return result;
    }

    result.effective = _find(path);
    result.inherited = _inherited(path);
    if (_local.contains(path))
    {
        result.local    = _local.value(path);
        result.distance = 0;
    }
    else if (result.effective && _parent)
    {
        result.distance = 1 + _parent->inspect(_prefix.isEmpty() ? path : _prefix + '/' + path).distance;
    }
    return result;
}

ConfigurationService::Block ConfigurationService::group(const QString& name) const
{
    return _valid && _validKey(name) && !name.contains('/') ? _block(name, false) : Block {};
}

quint64 ConfigurationService::revision(const QString& name) const
{
    return _groups.value(name).revision;
}

QVariantMap ConfigurationService::document(const std::shared_ptr<const SettingsSchema>& schema) const
{
    return _valid && schema ? _project(schema).document : QVariantMap {};
}

QVariantMap ConfigurationService::snapshot(const std::shared_ptr<const SettingsSchema>& schema,
                                           const QStringList&                           groups) const
{
    if (!_valid || !schema)
    {
        return {};
    }

    const auto& projection = _project(schema);
    auto        result     = groups.isEmpty() ? _values() : QVariantMap {};
    for (const auto& name : groups)
    {
        if (!projection.groups.contains(name))
        {
            if (const auto block = group(name))
            {
                result.insert(name, *block);
            }
        }
    }

    for (const auto& name : projection.groups)
    {
        if (!groups.isEmpty() && !groups.contains(name))
        {
            continue;
        }
        if (projection.values.contains(name))
        {
            result.insert(name, projection.values.value(name));
        }
        else
        {
            result.remove(name);
        }
    }
    return result;
}

void ConfigurationService::patchField(QVariantMap& values, const QString& path, const std::optional<QVariant>& value)
{
    if (_validKey(path))
    {
        patch(values, path.split('/'), 0, value);
    }
}

const ConfigurationService::Projection& ConfigurationService::_project(
    const std::shared_ptr<const SettingsSchema>& schema) const
{
    if (_projection && _projection->schema.lock() == schema)
    {
        return *_projection;
    }

    Projection next;
    next.schema = schema;
    QVariantMap explicitValues;
    for (const auto& field : schema->fields())
    {
        const auto name = first(field.settingsPath);
        if (!next.groups.contains(name))
        {
            next.groups.insert(name);
            if (const auto block = _block(name, true))
            {
                next.values.insert(name, *block);
            }
        }
        if (const auto value = _find(field.settingsPath))
        {
            explicitValues.insert(field.key, *value);
        }
    }

    next.document = schema->withDefaults(explicitValues);
    for (const auto& field : schema->fields())
    {
        if (!schema->isActive(field.key, next.document))
        {
            patchField(next.values, field.settingsPath, std::nullopt);
        }
        else if (!explicitValues.contains(field.key) && field.hasDefault)
        {
            patchField(next.values, field.settingsPath, field.defaultValue);
        }
    }
    _projection = std::move(next);
    return *_projection;
}

ConfigurationService::Block ConfigurationService::_block(const QString& name, bool pin) const
{
    const auto existing = _groups.constFind(name);
    if (existing != _groups.cend())
    {
        if (pin && !existing->pinned)
        {
            _groups[name].pinned = true;
            _inherited(name, true);
        }
        return existing->block;
    }

    const auto local = _readLocal(name);
    auto       block = _valid ? _resolve(name, local, pin) : Block {};
    if (block || pin)
    {
        _groups.insert(name, Entry {local, block, block ? ++_sequence : 0, pin});
    }
    return block;
}

ConfigurationService::Block ConfigurationService::_readLocal(const QString& name) const
{
    if (!_valid)
    {
        return {};
    }
    if (_source)
    {
        const auto it = _source->constFind(name);
        return it == _source->cend() ? Block {} : std::make_shared<const QVariant>(it.value());
    }
    return _local.contains(name) ? std::make_shared<const QVariant>(_local.value(name)) : Block {};
}

ConfigurationService::Block ConfigurationService::_resolve(const QString& name, const Block& local, bool pin) const
{
    if (!_parent)
    {
        return local;
    }

    Block base;
    if (_prefix.isEmpty())
    {
        base = _parent->_block(name, pin || local);
    }
    else if (const auto value = _inherited(name, pin || local))
    {
        base = std::make_shared<const QVariant>(*value);
    }
    if (!local)
    {
        return base;
    }
    if (base && base->typeId() == QMetaType::QVariantMap && local->typeId() == QMetaType::QVariantMap)
    {
        const auto map = local->toMap();
        if (map.isEmpty())
        {
            return base;
        }
        return std::make_shared<const QVariant>(merge(base->toMap(), map));
    }
    return local;
}

std::optional<QVariant> ConfigurationService::_find(const QString& path, bool pin) const
{
    const auto parts = path.split('/');
    const auto block = _block(parts.first(), pin);
    if (!block)
    {
        return {};
    }
    QVariant current = *block;
    for (qsizetype i = 1; i < parts.size(); ++i)
    {
        if (current.typeId() != QMetaType::QVariantMap)
        {
            return {};
        }
        const auto map   = current.toMap();
        const auto entry = map.constFind(parts[i]);
        if (entry == map.cend())
        {
            return {};
        }
        current = entry.value();
    }
    return current;
}

std::optional<QVariant> ConfigurationService::_inherited(const QString& path, bool pin) const
{
    if (!_parent)
    {
        return {};
    }
    return _parent->_find(_prefix.isEmpty() ? path : _prefix + '/' + path, pin);
}

bool ConfigurationService::_mapping(const QString& path) const
{
    QString prefix;
    for (const auto& part : path.split('/'))
    {
        prefix           = prefix.isEmpty() ? part : prefix + '/' + part;
        const auto value = _find(prefix);
        if (!value)
        {
            return true;
        }
        if (value->typeId() != QMetaType::QVariantMap)
        {
            return false;
        }
    }
    return true;
}

QVariantMap ConfigurationService::_values() const
{
    // Only explicit whole-document consumers need literal keys (including '/').
    // Cache the sparse local source, never a flattened tree per terminal.
    if (!_source)
    {
        _source = _local.values();
    }
    if (!_parent)
    {
        return *_source;
    }
    const auto base = _prefix.isEmpty() ? _parent->_values() : _parent->_find(_prefix).value_or(QVariant {}).toMap();
    return merge(base, *_source);
}

void ConfigurationService::_commit(const QStringList& paths)
{
    const auto    prefix = _local.path();
    QSet<QString> groups;
    for (const auto& path : paths)
    {
        if (path == prefix || prefix.startsWith(path + '/'))
        {
            _source.reset();
            _refresh({}, true);
            return;
        }
        if (prefix.isEmpty() || path.startsWith(prefix + '/'))
        {
            groups.insert(first(prefix.isEmpty() ? path : path.mid(prefix.size() + 1)));
        }
    }
    if (paths.isEmpty() || !groups.isEmpty())
    {
        _source.reset();
        _refresh(groups, paths.isEmpty());
    }
}

void ConfigurationService::_refresh(QSet<QString> groups, bool all, bool localChange)
{
    const bool wasValid = _valid;
    if (all)
    {
        _valid = _local.isValid()
              && (!_parent || (_parent->_valid && (_prefix.isEmpty() || _parent->_mapping(_prefix))));
        if (_parent && !_prefix.isEmpty())
        {
            _parent->_block(first(_prefix), true);
        }
        for (auto it = _groups.cbegin(); it != _groups.cend(); ++it)
        {
            groups.insert(it.key());
        }
    }

    QSet<QString> modified;
    for (const auto& name : std::as_const(groups))
    {
        auto it = _groups.find(name);
        if (it == _groups.end())
        {
            continue;
        }
        // Parent fan-out must not walk the shared session YAML once per terminal.
        if (localChange || wasValid != _valid)
        {
            it->local = _readLocal(name);
        }
        auto next = _valid ? _resolve(name, it->local, it->pinned) : Block {};
        if (next == it->block)
        {
            continue;
        }

        const bool different = !next || !it->block || !sameValue(*next, *it->block);
        if (different)
        {
            it->block    = std::move(next);
            it->revision = ++_sequence;
            modified.insert(name);
        }
        else if (_parent && _prefix.isEmpty() && next == _parent->_block(name, false))
        {
            // Resetting an equal override can restore sharing without a value change.
            it->block = std::move(next);
        }
        if (!it->block && !it->pinned)
        {
            _groups.erase(it);
        }
    }
    if (!modified.isEmpty() || wasValid != _valid)
    {
        if (_projection && (wasValid != _valid || _projection->groups.intersects(modified)))
        {
            _projection.reset();
        }
        _updateSlots(modified);
        emit _refreshed(modified, wasValid != _valid);
    }
}

void ConfigurationService::_updateSlots(const QSet<QString>& groups)
{
    const bool schedule = _pending.isEmpty();
    for (auto it = _slots.cbegin(); it != _slots.cend(); ++it)
    {
        if (!groups.contains(first(it.key())))
        {
            continue;
        }
        auto  next    = _find(it.key(), true);
        auto& current = *it.value();
        if (!equal(current, next))
        {
            if (!_pending.contains(it.key()))
            {
                _pending.insert(it.key(), current);
            }
            current = std::move(next);
        }
    }
    if (schedule && !_pending.isEmpty())
    {
        QMetaObject::invokeMethod(this, &ConfigurationService::_notify, Qt::QueuedConnection);
    }
}

void ConfigurationService::_notify()
{
    const auto  pending = std::exchange(_pending, {});
    QStringList paths;
    for (auto it = pending.cbegin(); it != pending.cend(); ++it)
    {
        if (!equal(it.value(), *_slots.value(it.key())))
        {
            paths.append(it.key());
        }
    }
    if (!paths.isEmpty())
    {
        paths.sort();
        emit changed(paths);
    }
}
