#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <Termaster/Core/Help/NodeDocumentation.h>
#include <Termaster/Core/Help/NodeReference.h>
#include <Termaster/Core/SettingsSchema.h>
#include <algorithm>
#include <exception>

namespace
{
QString label(const QVariant& value)
{
    const auto json = QJsonDocument(QJsonArray {QJsonValue::fromVariant(value)}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}
QJsonArray ports(int count, const QStringList& names, const QString& prefix)
{
    QJsonArray result;
    for (int i = 0; i < std::clamp(count, 0, 32); ++i)
    {
        result.append(i < names.size() && !names[i].isEmpty() ? names[i] : prefix + QString::number(i + 1));
    }
    return result;
}
} // namespace

QJsonObject NodeReference::describe(const ProcessorRegistry::Type& type)
{
    QJsonObject result {
        {"id", type.id},
        {"title", type.title},
        {"description", type.editor.value("description", type.definition.value("description")).toString()},
        {"inputs", ports(type.inputCount, type.inputNames, "Input")},
        {"outputs", ports(type.outputCount, type.outputNames, "Output")}
    };
    for (const auto& key : {"author", "version", "icon", "inputDescriptions", "outputDescriptions"})
    {
        if (type.editor.contains(key))
        {
            result.insert(key, QJsonValue::fromVariant(type.editor.value(key)));
        }
    }
    QJsonArray fields;
    try
    {
        if (!type.settingsSchema.isEmpty())
        {
            SettingsSchema schema(type.settingsSchema);
            auto           groups   = schema.groups();
            const auto     defaults = schema.withDefaults(type.defaults);
            std::stable_sort(groups.begin(), groups.end(), [](const auto& a, const auto& b) {
                return a.order < b.order;
            });
            auto ordered = schema.fields();
            auto rank    = [&](const QString& id) {
                for (int i = 0; i < groups.size(); ++i)
                {
                    if (groups[i].id == id)
                    {
                        return i;
                    }
                }
                return -1;
            };
            std::stable_sort(ordered.begin(), ordered.end(), [&](const auto& a, const auto& b) {
                return rank(a.group) == rank(b.group) ? a.order < b.order : rank(a.group) < rank(b.group);
            });
            for (const auto& field : ordered)
            {
                QString group = field.group;
                for (const auto& candidate : groups)
                {
                    if (candidate.id == field.group)
                    {
                        group = candidate.title;
                    }
                }
                const auto titles  = field.presentation.value("variantTitles").toMap();
                auto       caption = [&](const QVariant& value) {
                    const auto title = titles.value(value.toString()).toString();
                    return title.isEmpty() ? label(value) : title + " (" + value.toString() + ")";
                };
                QStringList constraints;
                for (const auto& choice : field.definition.value("enum").toList())
                {
                    constraints.append(caption(choice));
                }
                const auto& rules = field.definition;
                auto        bound = [&](const QString& name, const QString& prefix) {
                    if (rules.contains(name))
                    {
                        constraints.append(prefix + label(rules.value(name)));
                    }
                };
                if (rules.contains("minimum") && rules.contains("maximum"))
                {
                    constraints.append(label(rules.value("minimum")) + QStringLiteral("\u2013")
                                       + label(rules.value("maximum")));
                }
                else
                {
                    bound("minimum", "at least ");
                    bound("maximum", "at most ");
                }
                bound("const", "fixed at ");
                bound("exclusiveMinimum", "greater than ");
                bound("exclusiveMaximum", "less than ");
                bound("multipleOf", "multiple of ");
                bound("minLength", "minimum length ");
                bound("maxLength", "maximum length ");
                bound("pattern", "pattern ");
                bound("minItems", "minimum items ");
                bound("maxItems", "maximum items ");
                if (rules.value("uniqueItems").toBool())
                {
                    constraints.append("unique items");
                }
                QVariant value = type.defaults.contains(field.key) ? type.defaults.value(field.key) :
                                                                     field.defaultValue;
                if (field.widget == "password" || field.definition.value("writeOnly").toBool())
                {
                    value = {};
                }
                QString condition;
                if (!field.variants.isEmpty())
                {
                    condition = schema.discriminator() + " = " + field.variants.join(" | ");
                }
                auto display = titles.value(value.toString()).toString();
                if (display.isEmpty())
                {
                    display = value.isValid() ? label(value) : QStringLiteral("Not specified");
                    if (value.typeId() == QMetaType::Bool)
                    {
                        display = value.toBool() ? "On" : "Off";
                    }
                }
                static const QRegularExpression simpleKey("^[a-zA-Z_][a-zA-Z0-9_-]*$");
                const auto  key = simpleKey.match(field.key).hasMatch() ? field.key : label(field.key);
                QJsonObject item {
                    {         "key",                                               field.key},
                    {       "title",                                             field.title},
                    {       "group",                                                   group},
                    { "description",                                       field.description},
                    {        "type",                                              field.type},
                    {     "default",                          QJsonValue::fromVariant(value)},
                    {"defaultLabel",                                                 display},
                    {      "values",                                  constraints.join("; ")},
                    {   "condition",                                               condition},
                    {    "required",                                          field.required},
                    {        "path",                                      field.settingsPath},
                    {        "yaml", value.isValid() ? key + ": " + label(value) : QString()}
                };
                item.insert("active", schema.isActive(field.key, defaults));
                item.insert("notes", field.definition.value("x-documentation").toString());
                fields.append(item);
            }
        }
    }
    catch (const std::exception&)
    {
        result.insert("error", "The parameter schema could not be read.");
        fields = QJsonArray {};
    }
    result.insert("fields", fields);
    NodeDocumentation::attach(result, QJsonObject::fromVariantMap(type.editor.value("documentation").toMap()));
    return result;
}

QJsonObject NodeReference::describe(const ProcessorRegistry&       registry,
                                    const ProcessorRegistry::Type& type,
                                    const QVariantMap&             configuration)
{
    auto       result = describe(type);
    const auto guide  = type.editor.value("helpTopic").toString();
    if (!guide.isEmpty())
    {
        result.insert("guide", guide);
    }
    if (!type.available)
    {
        result.insert("description", QString("Unavailable: %1").arg(type.unavailableReason));
        return result;
    }
    if (type.kind != "lineflow" && type.kind != "tap" && type.references.isEmpty()
        && !type.editor.value("inlineCode").toBool() && !type.definition.contains("children"))
    {
        return result;
    }

    QString    error;
    const auto nodes = registry.properties(type.id, configuration, {}, &error);
    if (!nodes)
    {
        result.insert("error", error);
        return result;
    }
    QJsonArray fields;
    for (const auto& occurrence : *nodes)
    {
        auto child           = registry.type(occurrence.type).value_or(ProcessorRegistry::Type {});
        child.settingsSchema = occurrence.settingsSchema;
        if (!occurrence.editor.isEmpty())
        {
            child.editor = occurrence.editor;
        }
        const auto reference = describe(child);
        if (occurrence.path.isEmpty() && !occurrence.editor.isEmpty())
        {
            for (const auto& key : {"body", "description", "guide", "author", "version", "documentationError"})
            {
                if (reference.contains(key) && !reference.value(key).toString().isEmpty())
                {
                    result.insert(key, reference.value(key));
                }
            }
            for (const auto& key : {"assets", "related"})
            {
                if (reference.contains(key))
                {
                    result.insert(key, reference.value(key));
                }
            }
        }
        const auto entries = reference.value("fields").toArray();
        for (const auto& entry : entries)
        {
            auto field = entry.toObject();
            if (!occurrence.path.isEmpty())
            {
                if (!field.value("notes").toString().isEmpty() && !reference.value("assets").toObject().isEmpty())
                {
                    field.insert("assetOwner", occurrence.type);
                    auto childAssets = result.value("childAssets").toObject();
                    childAssets.insert(occurrence.type, reference.value("assets"));
                    result.insert("childAssets", childAssets);
                }
                auto group = occurrence.path;
                if (!field.value("group").toString().isEmpty())
                {
                    group += " / " + field.value("group").toString();
                }
                field.insert("group", group);
            }
            fields.append(field);
        }
    }
    result.insert("fields", fields);
    return result;
}
