#include "SettingsPages.h"

#include "InterfaceTheme.h"

#include <QFile>
#include <QHBoxLayout>
#include <QPushButton>
#include <QStyleFactory>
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
    if (id.startsWith("interface."))
    {
        root.insert("x-widget", "actionLayoutPage");
        root.insert("x-widget-options",
                    QVariantMap {
                        {"targetKind",
                         id == "interface.toolbars" ? "toolbar" :
                         id == "interface.menus"    ? "menu" :
                                                      "status"}
        });
    }
    envelope.insert("content", root);
    registry.registerSchema("@app",
                            std::make_shared<const SettingsSchema>(SettingsSchema::serializeValue(envelope)),
                            {"@app", id.startsWith("interface.") ? "interfaceDraft" : "settings"});
}
} // namespace

std::shared_ptr<const SettingsSchema> SettingsPages::general(const QVariantMap& titles)
{
    auto         envelope = SettingsSchema::parseValue(R"(version: 1
type: termaster.settings-schema
description: Selected terminal identity
content:
  title: General
  type: object
  x-page: {id: connections.general, category: connections, icon: sliders-horizontal, order: 10, scopes: [terminal]}
  x-groups: [{id: terminal, title: Terminal}]
  required: [name, type]
  properties:
    name: {title: Name, type: string, minLength: 1, maxLength: 256, pattern: '.*\S.*', x-group: terminal, x-order: 1}
    type:
      title: Connection type
      type: string
      description: Applying a different type stops the connection. Connect explicitly after applying.
      x-widget: enumCombo
      x-group: terminal
      x-order: 2
)")
                                .toMap();
    auto         root     = envelope.value("content").toMap();
    auto         fields   = root.value("properties").toMap();
    auto         selector = fields.value("type").toMap();
    QVariantList choices;
    for (const auto& key : titles.keys())
    {
        choices.append(key);
    }
    selector.insert("enum", choices);
    selector.insert("x-widget-options",
                    QVariantMap {
                        {"variantTitles", titles}
    });
    fields.insert("type", selector);
    root.insert("properties", fields);
    envelope.insert("content", root);
    return std::make_shared<const SettingsSchema>(SettingsSchema::serializeValue(envelope));
}

std::shared_ptr<const SettingsSchema> SettingsPages::connection(const QString&    type,
                                                                const QString&    title,
                                                                const QByteArray& descriptor)
{
    auto envelope = SettingsSchema::parseValue(descriptor).toMap();
    auto root     = envelope.value("content").toMap();
    if (!root.contains("x-page"))
    {
        root.insert("title", title);
        root.insert("x-page",
                    QVariantMap {
                        {           "id",                                            "connections." + type},
                        {     "category",                                                    "connections"},
                        {"terminal-type",                                                             type},
                        {       "scopes", QVariantList {"application", "workspace", "session", "terminal"}}
        });
        envelope.insert("content", root);
    }
    auto page = std::make_shared<const SettingsSchema>(SettingsSchema::serializeValue(envelope));
    if (page->page()->terminalType != type)
    {
        throw std::invalid_argument("Connection page belongs to a different terminal type");
    }
    return page;
}

void SettingsPages::install(SettingsRegistry& registry)
{
    registry.registerLayout("@app", SettingsLayout(resource("SettingsLayout")));
    const auto add = [&](const QString& name, const QString& node) {
        registry.registerSchema("@app", std::make_shared<const SettingsSchema>(resource(name)), {"@app", node});
    };
    auto appearance = SettingsSchema::parseValue(resource("InterfaceAppearance")).toMap();
    auto content    = appearance.value("content").toMap();
    auto properties = content.value("properties").toMap();
    auto theme      = properties.value("theme").toMap();
    auto ids        = theme.value("enum").toList();
    auto options    = theme.value("x-widget-options").toMap();
    auto names      = options.value("variantTitles").toMap();
    for (const auto& [id, preset] : InterfaceTheme::catalog().asKeyValueRange())
    {
        ids.append(id);
        names.insert(id, preset.name);
    }
    options.insert("variantTitles", names);
    theme.insert("enum", ids);
    theme.insert("x-widget-options", options);
    properties.insert("theme", theme);

    auto         style = properties.value("style").toMap();
    QVariantList choices {"default"};
    QVariantMap  titles {
        {"default", QObject::tr("Platform default")}
    };
    for (const auto& key : QStyleFactory::keys())
    {
        const auto id = key.toLower();
        if (titles.contains(id))
        {
            continue;
        }
        choices.append(id);
        titles.insert(id, key);
    }
    style.insert("enum", choices);
    style.insert("x-widget-options",
                 QVariantMap {
                     {"variantTitles", titles}
    });
    properties.insert("style", style);
    content.insert("properties", properties);
    appearance.insert("content", content);
    registry.registerSchema("@app",
                            std::make_shared<const SettingsSchema>(SettingsSchema::serializeValue(appearance)),
                            {"@app", "settings"});

    add("Shortcuts", "settings");
    add("Logging", "settings/logging");
    add("Plugins", "actions");
    add("Processors", "actions");
    add("ProcessorFavorites", "favorites");
    add("Lineflow", "pipeline");

    const auto         terminal = SettingsSchema::parseValue(resource("TerminalAppearance")).toMap();
    const QVariantList all {"application", "workspace", "session", "terminal"};
    section(registry,
            terminal,
            "terminal.fontColors",
            "Font & Colors",
            "text-cursor",
            10,
            {
                {  "text",   "Font",   {"fontFamily", "fontSize"}},
                {"colors", "Colors", {"foreground", "background"}}
    },
            all,
            true);
    section(registry,
            terminal,
            "terminal.screen",
            "Screen",
            "app-window",
            20,
            {
                {"cursor",  "Cursor",             {"cursorShape"}},
                {"screen", "Display", {"wrapLines", "scrollback"}}
    },
            all);
    section(registry,
            terminal,
            "terminal.input",
            "Input",
            "keyboard",
            30,
            {
                {    "input",  "Keyboard", {"inputMode", "localEcho"}},
                {"clipboard", "Clipboard",            {"pastePolicy"}}
    },
            all);
    section(registry,
            terminal,
            "terminal.sending",
            "Sending",
            "arrow-right",
            40,
            {
                {"commands",         "Commands", {"terminator", "customTerminator", "disconnectedPolicy"}},
                {"periodic", "Periodic sending",                                             {"periodMs"}}
    },
            all);
    section(registry,
            terminal,
            "terminal.commands",
            "Favorite Commands",
            "star",
            50,
            {
                {"commands", "Commands", {"favorites"}}
    },
            all);

    const auto ui = SettingsSchema::parseValue(resource("SettingsSchema")).toMap();
    section(registry,
            ui,
            "interface.toolbars",
            "Toolbars",
            "panel-top",
            10,
            {
                {"groups", "Toolbars", {"embeddedToolbar", "secondaryToolbar", "mainToolbar", "mainToolbarVisible"}}
    });
    section(registry,
            ui,
            "interface.menus",
            "Menus",
            "sliders-horizontal",
            20,
            {
                {"groups",
                 "Menus", {"fileMenu",
                  "editMenu",
                  "viewMenu",
                  "sessionMenu",
                  "terminalMenu",
                  "toolsMenu",
                  "helpMenu",
                  "terminalTabMenu",
                  "terminalDisplayMenu"}}
    });
    section(registry,
            ui,
            "interface.statusBars",
            "Status Bars",
            "panel-bottom",
            30,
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
