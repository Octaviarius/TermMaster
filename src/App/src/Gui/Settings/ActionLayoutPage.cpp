#include "ActionLayoutPage.h"

#include "ActionLayoutEditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <Termaster/Core/ActionLayouts.h>
#include <Termaster/Core/CommandRegistry.h>

QStringList ActionLayoutPage::targets()
{
    return {"toolbar/terminal",
            "toolbar/detached",
            "toolbar/main",
            "menu/file",
            "menu/edit",
            "menu/view",
            "menu/session",
            "menu/terminal",
            "menu/tools",
            "menu/help",
            "context/terminal-tab",
            "context/terminal-display",
            "status/terminal",
            "status/detached"};
}
QString ActionLayoutPage::path(const QString& target)
{
    static const QMap<QString, QString> paths {
        {        "toolbar/terminal",  "ui/terminalGroups/embedded/toolbar"},
        {        "toolbar/detached", "ui/terminalGroups/secondary/toolbar"},
        {            "toolbar/main",                      "ui/mainToolbar"},
        {         "status/terminal",   "ui/terminalGroups/embedded/status"},
        {         "status/detached",  "ui/terminalGroups/secondary/status"},
        {    "context/terminal-tab",                "ui/menus/terminalTab"},
        {"context/terminal-display",            "ui/menus/terminalDisplay"}
    };
    if (paths.contains(target))
    {
        return paths.value(target);
    }
    if (targets().contains(target) && target.startsWith("menu/"))
    {
        return "ui/menus/main/" + target.mid(5);
    }
    return {};
}
ActionLayoutPage::ActionLayoutPage(CommandRegistry&             commands,
                                   ActionLayouts&               layouts,
                                   const SettingsSchema::Field& field,
                                   QWidget*                     parent) : SettingsFieldEditor(parent)
{
    setObjectName("actionLayoutPage");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    _picker = new QComboBox(this);
    _picker->setObjectName("actionLayoutTarget");
    _picker->setAccessibleName(tr("Interface target"));
    const QString kind = field.presentation.value("targetKind").toString();
    auto*         row  = new QHBoxLayout;
    auto* label = new QLabel(kind == "toolbar" ? tr("Toolbar") : kind == "menu" ? tr("Menu") : tr("Status bar"), this);
    label->setBuddy(_picker);
    row->addWidget(label);
    _picker->setMinimumContentsLength(25);
    row->addWidget(_picker);
    row->addStretch();
    layout->addLayout(row);
    _stack = new QStackedWidget(this);
    _stack->setObjectName("actionLayoutTargets");
    layout->addWidget(_stack, 1);

    const QMap<QString, QString> titles {
        {        "toolbar/terminal",              tr("Terminal toolbar")},
        {        "toolbar/detached",     tr("Detached terminal toolbar")},
        {            "toolbar/main",           tr("Main window toolbar")},
        {         "status/terminal",           tr("Terminal status bar")},
        {         "status/detached",  tr("Detached terminal status bar")},
        {    "context/terminal-tab",     tr("Terminal tab context menu")},
        {"context/terminal-display", tr("Terminal display context menu")}
    };
    for (const auto& target : targets())
    {
        if (kind == "toolbar" && !target.startsWith("toolbar/"))
        {
            continue;
        }
        if (kind == "status" && !target.startsWith("status/"))
        {
            continue;
        }
        if (kind == "menu" && !(target.startsWith("menu/") || target.startsWith("context/")))
        {
            continue;
        }
        auto* editor = new ActionLayoutEditor(commands, layouts, target, _stack);
        _editors.insert(target, editor);
        _stack->addWidget(editor);
        auto caption = target.section('/', 1);
        caption[0]   = caption.at(0).toUpper();
        _picker->addItem(titles.value(target, tr("%1 menu").arg(caption)), target);
        connect(editor, &SettingsFieldEditor::valueChanged, this, [this, target, editor] {
            _values.insert(path(target), editor->value());
            emit valueChanged();
        });
    }
    connect(_picker, &QComboBox::currentIndexChanged, _stack, &QStackedWidget::setCurrentIndex);
    if (kind == "toolbar")
    {
        _mainVisible = new QCheckBox(tr("Show main window toolbar"), this);
        _mainVisible->setObjectName("mainToolbarVisible");
        row->addWidget(_mainVisible);
        connect(_mainVisible, &QCheckBox::toggled, this, [this](bool visible) {
            _values.insert("ui/toolbarVisible", visible);
            emit valueChanged();
        });
    }
}
bool ActionLayoutPage::confirmReset()
{
    QStringList affected;
    for (int i = 0; i < _picker->count(); ++i)
    {
        if (!_values.value(path(_picker->itemData(i).toString())).toMap().isEmpty())
        {
            affected.append(_picker->itemText(i));
        }
    }
    if (_mainVisible && _mainVisible->isChecked())
    {
        affected.append(_mainVisible->text());
    }
    return affected.isEmpty()
        || QMessageBox::question(this,
                                 tr("Restore defaults"),
                                 tr("Restore defaults for the following items?\n%1").arg(affected.join('\n')))
               == QMessageBox::Yes;
}
QVariant ActionLayoutPage::value() const
{
    return _values;
}
void ActionLayoutPage::setValue(const QVariant& value)
{
    const auto values = value.toMap();
    for (auto it = _editors.cbegin(); it != _editors.cend(); ++it)
    {
        const auto key  = path(it.key());
        const auto next = values.value(key, QVariantMap());
        if (it.value()->value() != next)
        {
            it.value()->setValue(next);
        }
    }
    _values = values;
    if (_mainVisible)
    {
        const QSignalBlocker block(_mainVisible);
        _mainVisible->setChecked(values.value("ui/toolbarVisible", false).toBool());
    }
}
bool ActionLayoutPage::selectTarget(const QString& target)
{
    int index = _picker->findData(target);
    if (index < 0)
    {
        return false;
    }
    _picker->setCurrentIndex(index);
    return true;
}
void ActionLayoutPage::commitBaseline()
{
    for (auto* editor : _editors)
    {
        editor->commitBaseline();
    }
}
