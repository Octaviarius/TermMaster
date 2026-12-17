#include <Termaster/Core/SettingsOverlay.h>
#include <utility>

SettingsOverlay::SettingsOverlay(Settings::Node base, Settings::Node overrides) :
    _service(new ConfigurationService(std::move(overrides),
                                      std::shared_ptr<ConfigurationService>(new ConfigurationService(std::move(base)))))
{
}

SettingsOverlay::SettingsOverlay(SettingsOverlay base, Settings::Node overrides) :
    _service(new ConfigurationService(std::move(overrides), std::move(base._service), std::move(base._prefix))),
    _validPath(base._validPath)
{
}

ConfigurationService& SettingsOverlay::configuration() const
{
    return *_service;
}

bool SettingsOverlay::isValid() const
{
    return _validPath && _service->_valid && (_prefix.isEmpty() || _service->_mapping(_prefix));
}

bool SettingsOverlay::contains(const QString& key) const
{
    return isValid() && ConfigurationService::_validKey(key) && ConfigurationService::_validKey(_key(key))
        && _service->_find(_key(key)).has_value();
}

QVariant SettingsOverlay::value(const QString& key, const QVariant& fallback) const
{
    if (!isValid() || !ConfigurationService::_validKey(key) || !ConfigurationService::_validKey(_key(key)))
    {
        return fallback;
    }
    return _service->_find(_key(key)).value_or(fallback);
}

bool SettingsOverlay::containsOverride(const QString& key) const
{
    return isValid() && ConfigurationService::_validKey(key) && ConfigurationService::_validKey(_key(key))
        && _service->_local.contains(_key(key));
}

QVariantMap SettingsOverlay::values() const
{
    if (!isValid())
    {
        return {};
    }
    return _prefix.isEmpty() ? _service->_values() : _service->_find(_prefix).value_or(QVariant {}).toMap();
}

bool SettingsOverlay::containsInherited(const QString& key) const
{
    return isValid() && ConfigurationService::_validKey(key) && ConfigurationService::_validKey(_key(key))
        && _service->_inherited(_key(key)).has_value();
}

int SettingsOverlay::inheritedDistance(const QString& key) const
{
    if (!containsInherited(key))
    {
        return -1;
    }
    const auto path = _service->_prefix.isEmpty() ? _key(key) : _service->_prefix + '/' + _key(key);
    return 1 + _service->_parent->inspect(path).distance;
}

QVariant SettingsOverlay::inheritedValue(const QString& key, const QVariant& fallback) const
{
    if (!isValid() || !ConfigurationService::_validKey(key) || !ConfigurationService::_validKey(_key(key)))
    {
        return fallback;
    }
    return _service->_inherited(_key(key)).value_or(fallback);
}

bool SettingsOverlay::setValue(const QString& key, const QVariant& value, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (!isValid() || !ConfigurationService::_validKey(key) || !ConfigurationService::_validKey(_key(key)))
    {
        if (error)
        {
            *error = "Invalid or expired settings overlay scope or key";
        }
        return false;
    }
    return _service->_local.setValue(_key(key), value, error);
}

bool SettingsOverlay::remove(const QString& key, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (!isValid() || !ConfigurationService::_validKey(key) || !ConfigurationService::_validKey(_key(key)))
    {
        if (error)
        {
            *error = "Invalid or expired settings overlay scope or key";
        }
        return false;
    }
    return _service->_local.remove(_key(key), error);
}

bool SettingsOverlay::applyValues(QVariantMap values, QStringList removed, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (!isValid())
    {
        if (error)
        {
            *error = "Invalid or expired settings overlay scope";
        }
        return false;
    }
    QVariantMap prefixed;
    QStringList prefixedRemoved;
    for (auto it = values.cbegin(); it != values.cend(); ++it)
    {
        if (!ConfigurationService::_validKey(it.key()) || !ConfigurationService::_validKey(_key(it.key())))
        {
            if (error)
            {
                *error = "Invalid settings key";
            }
            return false;
        }
        prefixed.insert(_key(it.key()), it.value());
    }
    for (const auto& key : removed)
    {
        if (!ConfigurationService::_validKey(key) || !ConfigurationService::_validKey(_key(key)))
        {
            if (error)
            {
                *error = "Invalid settings key";
            }
            return false;
        }
        prefixedRemoved.append(_key(key));
    }
    return _service->_local.applyValues(prefixed, prefixedRemoved, error);
}

SettingsOverlay SettingsOverlay::node(const QString& path) const
{
    auto scoped = *this;
    if (!path.isEmpty())
    {
        scoped._prefix    = _key(path);
        scoped._validPath = _validPath && ConfigurationService::_validKey(path)
                         && ConfigurationService::_validKey(scoped._prefix);
    }
    return scoped;
}

QString SettingsOverlay::_key(const QString& key) const
{
    return _prefix.isEmpty() ? key : _prefix + '/' + key;
}
