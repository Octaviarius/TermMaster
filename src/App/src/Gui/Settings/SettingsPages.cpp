#include "SettingsPages.h"

#include <QFile>
#include <QHBoxLayout>
#include <QPushButton>
#include <stdexcept>

namespace
{
QByteArray resource(const QString& name)
{
    QFile file(":/Termaster/App/" + name + ".yaml");
    if (!file.open(QIODevice::ReadOnly))
    {
        throw std::runtime_error(file.errorString().toStdString());
    }
    return file.readAll();
}

struct Group
{
    QString     id;
    QString     title;
    QStringList fields;
};

// Reuse the same field definitions as contextual help and the creation wizard.
void section(SettingsRegistry&   registry,
             const QVariantMap&  descriptor,
             const QString&      id,
             const QString&      title,
             const QString&      icon,
             int                 order,
             const QList<Group>& groups,
             const QVariantList& scopes  = {"application"},
             bool                preview = false)
{
    auto envelope = descriptor;
    auto root     = descriptor.value("content").toMap();
    if (!preview)
    {
        root.remove("x-widget");
        root.remove("x-widget-options");
    }
    const auto   source = root.value("properties").toMap();
    QVariantMap  fields;
    QVariantList required;
    QVariantList layout;
    for (const auto& group : groups)
    {
        layout.append(QVariantMap {
            {   "id",      group.id},
            {"title",   group.title},
            {"order", layout.size()}
        });
        for (const auto& key : group.fields)
        {
            if (!source.contains(key))
            {
                throw std::logic_error("Unknown settings property");
            }
            auto field = source.value(key).toMap();
            field.insert("x-group", group.id);
            field.insert("x-order", fields.size());
            fields.insert(key, field);
            if (root.value("required").toList().contains(key))
            {
                required.append(key);
            }
        }
    }
    root.insert("title", title);
    root.insert("properties", fields);
    root.remove("required");
    if (!required.isEmpty())
    {
        root.insert("required", required);
    }
    root.insert("x-groups", layout);
    root.insert("x-page",
                QVariantMap {
                    {"id", id},
                    {"category", id.section('.', 0, 0)},
                    {"scopes", scopes},
                    {"icon", icon},
                    {"order", order}
    });
    envelope.insert("content", root);
    registry.registerSchema("@app",
                            std::make_shared<const SettingsSchema>(SettingsSchema::serializeValue(envelope)),
                            {"@app", "settings"});
}
} // namespace

void SettingsPages::install(SettingsRegistry& registry)
{
    registry.registerLayout("@app", SettingsLayout(resource("SettingsLayout")));
    const auto add = [&](const QString& name, const QString& node) {
        registry.registerSchema("@app", std::make_shared<const SettingsSchema>(resource(name)), {"@app", node});
    };
    add("Shortcuts", "settings");
    add("Logging", "settings/logging");
    add("Plugins", "actions");

    const auto ui = SettingsSchema::parseValue(resource("SettingsSchema")).toMap();
    section(registry,
            ui,
            "interface.toolbars",
            "Toolbars",
            "panel-top",
            10,
            {
                {"groups", "Terminal groups", {"embeddedToolbar", "secondaryToolbar"}}
    });
    section(registry,
            ui,
            "interface.statusBars",
            "Status Bars",
            "panel-bottom",
            20,
            {
                {"groups", "Terminal groups", {"embeddedStatus", "secondaryStatus"}}
    });
}

SettingsActionEditor::SettingsActionEditor(const QString& title, std::function<void()> invoke, QWidget* parent) :
    SettingsFieldEditor(parent)
{
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* button = new QPushButton(title, this);
    layout->addWidget(button);
    layout->addStretch();
    connect(button, &QPushButton::clicked, this, std::move(invoke));
}

QVariant SettingsActionEditor::value() const
{
    return true;
}

void SettingsActionEditor::setValue(const QVariant&)
{
}
