#include "SettingsMetadata.h"

#include <QSet>
#include <Termaster/Core/SettingsSchema.h>
#include <limits>
#include <stdexcept>

namespace
{
using Scope = SettingsLayout::Scope;

void require(bool valid, const char* message)
{
    if (!valid)
    {
        throw std::invalid_argument(message);
    }
}

Scope scope(const QString& name)
{
    if (name == "application")
    {
        return Scope::Application;
    }
    if (name == "workspace")
    {
        return Scope::Workspace;
    }
    if (name == "session")
    {
        return Scope::Session;
    }
    if (name == "terminal")
    {
        return Scope::Terminal;
    }
    throw std::invalid_argument("Unknown settings scope");
}

QVariantMap mapping(const QVariant& value)
{
    require(value.typeId() == QMetaType::QVariantMap, "Expected settings layout mapping");
    return value.toMap();
}

int integer(const QVariant& value)
{
    const auto number = value.toLongLong();
    require(value.typeId() == QMetaType::LongLong && number >= std::numeric_limits<int>::min()
                && number <= std::numeric_limits<int>::max(),
            "Expected 32-bit layout integer");
    return int(number);
}

SettingsLayout::Window parseWindow(Scope target, const QVariantMap& map)
{
    using namespace SettingsMetadata;
    checkKeys(map, {"title", "initial", "category-order"});
    SettingsLayout::Window window;
    window.title = label(map, "title");
    if (map.contains("category-order"))
    {
        const auto orders = mapping(map.value("category-order"));
        for (auto it = orders.cbegin(); it != orders.cend(); ++it)
        {
            require(!it.key().trimmed().isEmpty(), "Empty category ID");
            window.categoryOrder.insert(it.key(), integer(it.value()));
        }
    }

    if (map.value("initial").typeId() == QMetaType::QVariantMap)
    {
        const auto initial = map.value("initial").toMap();
        const auto flag    = initial.value("connection-for-current-type");
        require(target == Scope::Terminal && initial.size() == 1 && flag.typeId() == QMetaType::Bool && flag.toBool(),
                "Invalid dynamic initial page");
        window.connectionForCurrentType = true;
    }
    else if (map.contains("initial"))
    {
        window.initial = label(map, "initial");
    }
    return window;
}
} // namespace

void SettingsMetadata::checkKeys(const QVariantMap& map, const QStringList& allowed)
{
    for (auto it = map.cbegin(); it != map.cend(); ++it)
    {
        require(allowed.contains(it.key()), "Unknown layout attribute");
    }
}

QString SettingsMetadata::label(const QVariantMap& map, const QString& key)
{
    const auto value = map.value(key);
    require(value.typeId() == QMetaType::QString && !value.toString().trimmed().isEmpty(),
            "Expected nonempty layout string");
    return value.toString();
}

SettingsLayout::Scopes SettingsMetadata::scopes(const QVariant& value)
{
    require(value.typeId() == QMetaType::QVariantList && !value.toList().isEmpty(), "Expected nonempty scope list");
    SettingsLayout::Scopes result;
    for (const auto& entry : value.toList())
    {
        const auto flag = scope(entry.toString());
        require(!result.testFlag(flag), "Duplicate scope");
        result |= flag;
    }
    return result;
}

SettingsLayout::Anchor SettingsMetadata::anchor(const QVariantMap& map, bool field)
{
    const QString before = field ? "x-before" : "before";
    const QString after  = field ? "x-after" : "after";
    require(!map.contains(before) || !map.contains(after), "Only one placement constraint is allowed");
    return {map.contains(before) ? label(map, before) : QString(), map.contains(after) ? label(map, after) : QString()};
}

SettingsLayout::SettingsLayout(const QByteArray& descriptor)
{
    using namespace SettingsMetadata;
    const auto envelope = mapping(SettingsSchema::parseValue(descriptor));
    require(integer(envelope.value("version")) == 1 && label(envelope, "type") == "termaster.settings-layout",
            "Expected settings layout version 1");
    label(envelope, "description");
    const auto content = mapping(envelope.value("content"));
    checkKeys(content, {"categories", "windows"});
    QSet<QString> ids;
    if (content.contains("categories"))
    {
        const auto categories = content.value("categories");
        require(categories.typeId() == QMetaType::QVariantList, "Expected category list");
        for (const auto& item : categories.toList())
        {
            const auto map = mapping(item);
            checkKeys(map, {"id", "title", "icon", "order", "before", "after"});
            const auto id = label(map, "id");
            require(!ids.contains(id), "Duplicate category ID");
            ids.insert(id);
            _categories.append({id,
                                label(map, "title"),
                                map.contains("icon") ? label(map, "icon") : QString(),
                                map.contains("order") ? integer(map.value("order")) : 0,
                                anchor(map)});
        }
    }

    if (content.contains("windows"))
    {
        const auto windows = mapping(content.value("windows"));
        for (auto it = windows.cbegin(); it != windows.cend(); ++it)
        {
            const auto target = scope(it.key());
            _windows.insert(target, parseWindow(target, mapping(it.value())));
        }
    }
    require(!_categories.isEmpty() || !_windows.isEmpty(), "Empty settings layout");
}

const QList<SettingsLayout::Category>& SettingsLayout::categories() const
{
    return _categories;
}

const QMap<SettingsLayout::Scope, SettingsLayout::Window>& SettingsLayout::windows() const
{
    return _windows;
}
