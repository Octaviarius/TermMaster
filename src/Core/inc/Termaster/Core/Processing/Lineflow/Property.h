#pragma once

#include <QDir>
#include <QString>
#include <QVariant>
#include <QVariantMap>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace termaster::lineflow
{
template <class>
class Properties;

class Path
{
public:
    Path() = default;
    explicit Path(QString value) : _value(std::move(value))
    {
    }
    QString value() const
    {
        return _value;
    }

private:
    QString _value;
};

template <class T>
class Property
{
public:
    const T& value() const
    {
        return _value;
    }

private:
    template <class>
    friend class Properties;
    T _value {};
};

namespace detail
{
    template <class V>
    struct PropertyValueType
    {
        using Type = V;
    };
    template <class V>
    struct PropertyValueType<Property<V>>
    {
        using Type = V;
    };
    template <class V>
    using PropertyValue = typename PropertyValueType<V>::Type;

    template <class V>
    QString propertyType()
    {
        using T = PropertyValue<V>;
        if constexpr (std::is_same_v<T, bool>)
        {
            return QStringLiteral("boolean");
        }
        else if constexpr (std::is_same_v<T, int> || std::is_same_v<T, qint64>)
        {
            return QStringLiteral("integer");
        }
        else if constexpr (std::is_same_v<T, double>)
        {
            return QStringLiteral("number");
        }
        else
        {
            static_assert(std::is_same_v<T, QString> || std::is_same_v<T, Path> || std::is_enum_v<T>,
                          "Unsupported property type");
            return QStringLiteral("string");
        }
    }

    inline bool integerVariant(const QVariant& value)
    {
        const auto type = value.metaType().id();
        return type == QMetaType::Int || type == QMetaType::UInt || type == QMetaType::LongLong
            || type == QMetaType::ULongLong;
    }

    inline double propertyNumber(const QVariant& value)
    {
        if ((!integerVariant(value) && value.metaType().id() != QMetaType::Double) || !std::isfinite(value.toDouble())
            || std::abs(value.toDouble()) > 9007199254740991.0)
        {
            throw std::invalid_argument("Property number exceeds supported exact numeric range");
        }
        return value.toDouble();
    }

    template <class V>
    V propertyValue(const QVariant& raw, const QVariantMap& field, const QString& directory)
    {
        const auto fail = [] { throw std::invalid_argument("Invalid property value"); };
        if (field.contains(QStringLiteral("enum")))
        {
            bool found = false;
            for (const auto& choice : field.value(QStringLiteral("enum")).toList())
            {
                if (choice.metaType() == raw.metaType() && choice == raw)
                {
                    found = true;
                }
                else if ((integerVariant(choice) || choice.metaType().id() == QMetaType::Double)
                         && (integerVariant(raw) || raw.metaType().id() == QMetaType::Double)
                         && propertyNumber(choice) == propertyNumber(raw))
                {
                    found = true;
                }
            }
            if (!found)
            {
                fail();
            }
        }

        if constexpr (std::is_same_v<V, bool>)
        {
            if (raw.metaType().id() != QMetaType::Bool)
            {
                fail();
            }
            return raw.toBool();
        }
        else if constexpr (std::is_same_v<V, QString> || std::is_same_v<V, Path>)
        {
            if (raw.metaType().id() != QMetaType::QString)
            {
                fail();
            }
            const auto text = raw.toString();
            if (field.contains(QStringLiteral("maxLength")))
            {
                const auto maximum = propertyNumber(field.value(QStringLiteral("maxLength")));
                if (maximum < 0 || std::floor(maximum) != maximum || text.toUcs4().size() > maximum)
                {
                    throw std::invalid_argument("String exceeds maxLength");
                }
            }
            if constexpr (std::is_same_v<V, Path>)
            {
                return Path(
                    QDir::cleanPath(QDir::isAbsolutePath(text) ? text : QDir(directory).absoluteFilePath(text)));
            }
            else
            {
                return text;
            }
        }
        else
        {
            static_assert(std::is_same_v<V, int> || std::is_same_v<V, qint64> || std::is_same_v<V, double>,
                          "Enum properties require a serialized string lookup table");
            if constexpr (!std::is_same_v<V, double>)
            {
                if (!integerVariant(raw))
                {
                    fail();
                }
            }
            const auto number = propertyNumber(raw);
            if (field.contains(QStringLiteral("minimum"))
                && number < propertyNumber(field.value(QStringLiteral("minimum"))))
            {
                fail();
            }
            if (field.contains(QStringLiteral("maximum"))
                && number > propertyNumber(field.value(QStringLiteral("maximum"))))
            {
                fail();
            }
            if (field.contains(QStringLiteral("multipleOf")))
            {
                const auto step = propertyNumber(field.value(QStringLiteral("multipleOf")));
                if (step <= 0)
                {
                    fail();
                }
                const auto quotient = number / step;
                if (!std::isfinite(quotient) || std::abs(quotient - std::round(quotient)) > 1e-9)
                {
                    fail();
                }
            }
            if (number < static_cast<double>(std::numeric_limits<V>::lowest())
                || number > static_cast<double>(std::numeric_limits<V>::max()))
            {
                fail();
            }
            return static_cast<V>(number);
        }
    }
} // namespace detail
} // namespace termaster::lineflow
