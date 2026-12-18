#pragma once

#include <QJsonDocument>
#include <QVariantMap>
#include <Termaster/Core/Processing/Lineflow/Property.h>
#include <algorithm>
#include <any>
#include <concepts>
#include <functional>
#include <vector>

namespace termaster::lineflow
{
/** Typed configuration plan owned by a frozen node description. */
template <class T>
class Properties
{
public:
    using Setter = std::function<void(T&)>;

private:
    struct Field
    {
        QString                                                              key;
        QVariantMap                                                          schema;
        std::any                                                             member;
        std::any                                                             choices;
        std::function<bool(const Field&)>                                    matches;
        QString                                                              condition;
        std::function<Setter(const Field&, const QVariant&, const QString&)> prepare;
    };

public:
    template <class V>
    class Builder
    {
    public:
        Builder(Properties& owner, size_t i) : _owner(owner), _index(i)
        {
        }
        Builder& title(const QString& v)
        {
            return _set("title", v);
        }
        Builder& group(const QString& v)
        {
            return _set("x-group", v);
        }
        Builder& order(int v)
        {
            return _set("x-order", v);
        }
        Builder& description(const QString& v)
        {
            return _set("description", v);
        }
        Builder& documentation(const QString& v)
        {
            _owner._notes.insert(_field().key, v);
            return *this;
        }
        Builder& widget(const QString& v)
        {
            return _set("x-widget", v);
        }
        Builder& readOnly(bool v = true)
        {
            return _set("readOnly", v);
        }
        Builder& maxLength(int v)
            requires std::same_as<V, QString>
        {
            if (v < 0)
            {
                throw std::invalid_argument("Negative maximum length");
            }
            return _set("maxLength", v);
        }
        Builder& range(V low, V high)
            requires std::is_arithmetic_v<V>
        {
            if (low > high)
            {
                throw std::invalid_argument("Reversed property range");
            }
            return _set("minimum", low)._set("maximum", high);
        }
        Builder& step(V v)
            requires std::is_arithmetic_v<V>
        {
            if (!(v > 0))
            {
                throw std::invalid_argument("Invalid property step");
            }
            return _set("multipleOf", v);
        }
        Builder& defaultValue(const QVariant& v)
        {
            return _set("default", v);
        }
        Builder& choices(const QVariantList& values)
        {
            if (values.isEmpty())
            {
                throw std::invalid_argument("Empty property choices");
            }
            return _set("enum", values);
        }
        Builder& values(const QMap<QString, V>& table)
            requires std::is_enum_v<V>
        {
            _field().choices = table;
            QVariantList keys;
            for (const auto& key : table.keys())
            {
                keys.append(key);
            }
            return choices(keys);
        }
        Builder& options(const QVariantMap& options)
        {
            return _set("x-widget-options", options);
        }
        Builder& suffix(const QString& label)
        {
            auto values = _field().schema.value("x-widget-options").toMap();
            values.insert("suffix", label);
            return options(values);
        }
        template <class M>
        Builder& when(M T::* selector, const QString& value)
        {
            auto& field   = _field();
            field.matches = [selector](const Field& candidate) {
                const auto p = std::any_cast<M T::*>(&candidate.member);
                return p && *p == selector;
            };
            field.condition = value;
            return *this;
        }

    private:
        Properties& _owner;
        size_t      _index;
        Field&      _field()
        {
            return _owner._fields.at(_index);
        }
        Builder& _set(const QString& key, const QVariant& value)
        {
            _field().schema.insert(key, value);
            return *this;
        }
    };

    template <class M>
    auto add(const QString& key, M T::* member)
    {
        using V = detail::PropertyValue<M>;
        if (!member)
        {
            throw std::invalid_argument("Null property member");
        }
        for (const auto& field : _fields)
        {
            const auto prior = std::any_cast<M T::*>(&field.member);
            if (prior && *prior == member)
            {
                throw std::invalid_argument("Duplicate property member");
            }
        }
        auto& field  = _fields.emplace_back();
        field.key    = key;
        field.member = member;
        auto label   = key.toLower().replace('_', ' ');
        label[0]     = label.front().toUpper();
        field.schema = {
            {           "type", detail::propertyType<V>()},
            {          "title",                     label},
            {"x-settings-path",                       key},
            {        "x-order",   int(_fields.size() - 1)}
        };
        if constexpr (std::same_as<V, Path>)
        {
            field.schema.insert("x-widget", "filePath");
        }
        field.prepare = [member](const Field& f, const QVariant& raw, const QString& directory) -> Setter {
            auto value = [&]() -> V {
                if constexpr (std::is_enum_v<V>)
                {
                    auto        key   = detail::propertyValue<QString>(raw, f.schema, directory);
                    const auto* table = std::any_cast<QMap<QString, V>>(&f.choices);
                    if (!table || !table->contains(key))
                    {
                        throw std::invalid_argument("Unknown enum value");
                    }
                    return table->value(key);
                }
                else
                {
                    return detail::propertyValue<V>(raw, f.schema, directory);
                }
            }();
            return [value, member](T& instance) {
                if constexpr (std::same_as<V, M>)
                {
                    instance.*member = value;
                }
                else
                {
                    (instance.*member)._value = value;
                }
            };
        };
        return Builder<V>(*this, _fields.size() - 1);
    }

    std::vector<Setter> prepare(const QVariantMap& values, const QString& directory) const
    {
        std::vector<Setter> setters;
        for (const auto& field : _fields)
        {
            const auto fallback = field.schema.value("default");
            if (!fallback.isValid())
            {
                throw std::invalid_argument(("Missing property default: " + field.key).toStdString());
            }
            try
            {
                setters.emplace_back(field.prepare(field, values.value(field.key, fallback), directory));
            }
            catch (const std::invalid_argument& e)
            {
                throw std::invalid_argument(field.key.toStdString() + ": " + e.what());
            }
        }
        return setters;
    }

    QVariantMap documentation() const
    {
        return _notes;
    }

    QByteArray schema(const QString& title, QVariantMap& defaults) const
    {
        prepare({}, QString());
        QVariantMap  common;
        QVariantList required;
        const Field* selector = nullptr;
        QVariantList choices;
        for (const auto& field : _fields)
        {
            defaults.insert(field.key, field.schema.value("default"));
            if (!field.matches)
            {
                common.insert(field.key, field.schema);
                required.append(field.key);
                continue;
            }
            const auto it = std::find_if(_fields.begin(), _fields.end(), field.matches);
            if (it == _fields.end() || it->matches || (selector && selector != &*it))
            {
                throw std::invalid_argument("Expected a single unconditional selector");
            }
            selector = &*it;
            choices  = selector->schema.value("enum").toList();
            if (selector->schema.value("type") != "string" || choices.size() < 2 || !choices.contains(field.condition))
            {
                throw std::invalid_argument("Unknown condition or non-string selector");
            }
        }
        QVariantMap root {
            {   "$schema", "http://json-schema.org/draft-07/schema#"},
            {      "type",                                  "object"},
            {"properties",                                    common},
            {  "required",                                  required}
        };
        if (selector)
        {
            QVariantList branches;
            for (const auto& choice : choices)
            {
                QVariantMap fields {
                    {selector->key, QVariantMap {{"const", choice}}}
                };
                QVariantList keys {selector->key};
                for (const auto& field : _fields)
                {
                    if (field.matches && field.condition == choice.toString())
                    {
                        fields.insert(field.key, field.schema);
                        keys.append(field.key);
                    }
                }
                branches.append(QVariantMap {
                    {     "title", choice},
                    {"properties", fields},
                    {  "required",   keys}
                });
            }
            root.insert("oneOf", branches);
        }
        const QVariantMap document {
            {    "version",                           1},
            {       "type", "termaster.settings-schema"},
            {"description",    title + " configuration"},
            {    "content",                        root}
        };
        return QJsonDocument::fromVariant(document).toJson(QJsonDocument::Compact);
    }

private:
    QVariantMap        _notes;
    std::vector<Field> _fields;
};
} // namespace termaster::lineflow
