#include "ActionLayoutEditor.h"

#include "SettingsTreeDelegate.h"

#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QStyle>
#include <QTimer>
#include <QTreeWidget>
#include <QUndoCommand>
#include <QUndoStack>
#include <QUuid>
#include <QVBoxLayout>
#include <Termaster/Core/ActionLayouts.h>
#include <Termaster/Core/CommandRegistry.h>
#include <Termaster/Core/Gui/Action/MenuActionContainer.h>
#include <Termaster/Core/Gui/Action/ToolbarActionContainer.h>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/ToolbarStyle.h>

namespace
{
QString actionCaption(const QString& text)
{
    QString caption;
    for (qsizetype i = 0; i < text.size(); ++i)
    {
        if (text[i] == '&')
        {
            if (i + 1 == text.size() || text[i + 1] != '&')
            {
                continue;
            }
            ++i;
        }
        caption.append(text[i]);
    }
    return caption;
}

class DraftCommand final : public QUndoCommand
{
public:
    std::function<void(bool)> apply;
    explicit DraftCommand(std::function<void(bool)> operation) : apply(std::move(operation))
    {
    }
    void undo() override
    {
        apply(false);
    }
    void redo() override
    {
        apply(true);
    }
};
class LayoutTree final : public QTreeWidget
{
public:
    std::function<void(QTreeWidgetItem*, QTreeWidgetItem*, int)> dropped;
    QTreeWidget*                                                 catalog  = nullptr;
    bool                                                         dragging = false;
    explicit LayoutTree(QWidget* parent) : QTreeWidget(parent)
    {
        setDragEnabled(true);
        setAcceptDrops(true);
        setDropIndicatorShown(true);
        setDragDropMode(DragDrop);
    }

protected:
    void startDrag(Qt::DropActions) override
    {
        dragging = true;
        QTreeWidget::startDrag(Qt::CopyAction);
        dragging = false;
    }
    void dragEnterEvent(QDragEnterEvent* event) override
    {
        if (event->source() == this || event->source() == catalog)
        {
            event->acceptProposedAction();
        }
        else
        {
            event->ignore();
        }
    }
    void dragMoveEvent(QDragMoveEvent* event) override
    {
        if (event->source() == this || event->source() == catalog)
        {
            QTreeWidget::dragMoveEvent(event);
            event->acceptProposedAction();
        }
        else
        {
            event->ignore();
        }
    }
    void dropEvent(QDropEvent* event) override
    {
        auto* source      = qobject_cast<QTreeWidget*>(event->source());
        auto* destination = itemAt(event->position().toPoint());
        if (!source || (source != this && source != catalog) || !destination)
        {
            event->ignore();
            return;
        }
        auto* item = source->currentItem();
        if (!item)
        {
            return;
        }
        int row = -1;
        if (destination->parent())
        {
            row = destination->parent()->indexOfChild(destination);
            if (event->position().y() >= visualItemRect(destination).center().y())
            {
                ++row;
            }
            destination = destination->parent();
        }
        dropped(item, destination, row);
        event->acceptProposedAction();
    }
};
} // namespace
ActionLayoutEditor::ActionLayoutEditor(CommandRegistry& commands,
                                       ActionLayouts&   layouts,
                                       const QString&   target,
                                       QWidget*         parent) :
    SettingsFieldEditor(parent), _commands(commands), _layouts(layouts), _target(target)
{
    setObjectName("actionLayoutEditor");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* panes = new QHBoxLayout;
    auto* left  = new QVBoxLayout;
    left->addWidget(new QLabel(tr("Available actions"), this));
    _search = new QLineEdit(this);
    _search->setObjectName("actionLayoutSearch");
    _search->setPlaceholderText(tr("Search actions…"));
    _search->setAccessibleName(tr("Search available actions"));
    left->addWidget(_search);
    _catalog = new LayoutTree(this);
    _catalog->setAcceptDrops(false);
    _catalog->setDragDropMode(QAbstractItemView::DragOnly);
    _catalog->setObjectName("actionLayoutCatalog");
    _catalog->setHeaderHidden(true);
    _catalog->setColumnCount(2);
    _catalog->header()->setStretchLastSection(false);
    _catalog->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    _catalog->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    _catalog->setColumnWidth(1, 24);
    _catalog->setMinimumWidth(120);
    _catalog->setIndentation(16);
    _catalog->setItemDelegate(new SettingsTreeDelegate(_catalog));
    _catalog->setDragEnabled(true);
    _catalog->setAccessibleName(tr("Available actions"));
    left->addWidget(_catalog);
    auto* assignedHint = new QLabel(tr("✓ Already on this target"), this);
    assignedHint->setForegroundRole(QPalette::PlaceholderText);
    left->addWidget(assignedHint);
    panes->addLayout(left, 1);
    auto* middle = new QVBoxLayout;
    middle->addStretch();
    auto button = [this](QLayout* layout, const QString& text, const QString& name, std::function<void()> callback) {
        auto* control = new QPushButton(text, this);
        control->setObjectName(name);
        control->setAccessibleName(text);
        control->setToolTip(text);
        control->setAutoDefault(false);
        const QMap<QString, QString> icons {
            {        "actionLayoutAdd",  "arrow-right"},
            {     "actionLayoutRemove",   "arrow-left"},
            {   "actionLayoutAddGroup",         "plus"},
            {"actionLayoutRenameGroup",       "pencil"},
            {"actionLayoutDeleteGroup",        "trash"},
            {         "actionLayoutUp",   "chevron-up"},
            {       "actionLayoutDown", "chevron-down"}
        };
        control->setIcon(name == "actionLayoutRemove" ? style()->standardIcon(QStyle::SP_ArrowLeft) :
                                                        Icons::icon(icons.value(name)));
        if (name != "actionLayoutAddGroup")
        {
            control->setText({});
            control->setFixedSize(32, 32);
        }
        else
        {
            control->setText(tr("Add group"));
        }
        layout->addWidget(control);
        connect(control, &QPushButton::clicked, this, callback);
        return control;
    };
    button(middle, tr("Add →"), "actionLayoutAdd", [this] { _add(); });
    button(middle, tr("← Remove"), "actionLayoutRemove", [this] { _remove(); });
    middle->addStretch();
    panes->addLayout(middle);
    auto* right   = new QVBoxLayout;
    auto* heading = new QHBoxLayout;
    heading->addWidget(new QLabel(tr("Groups and actions"), this));
    heading->addStretch();
    auto* count = new QLabel(this);
    count->setObjectName("actionLayoutCount");
    count->setForegroundRole(QPalette::PlaceholderText);
    heading->addWidget(count);
    right->addLayout(heading);
    auto* tree    = new LayoutTree(this);
    _tree         = tree;
    tree->catalog = _catalog;
    _tree->setObjectName("actionLayoutTree");
    _tree->setHeaderHidden(true);
    _tree->setColumnCount(2);
    _tree->header()->setStretchLastSection(false);
    _tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    _tree->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    _tree->setColumnWidth(1, 24);
    _tree->setMinimumWidth(140);
    _tree->setIndentation(18);
    _tree->setItemDelegate(new SettingsTreeDelegate(_tree));
    _tree->setAccessibleName(tr("Groups and actions"));
    right->addWidget(_tree);
    auto* controls = new QHBoxLayout;
    button(controls, tr("Add group"), "actionLayoutAddGroup", [this] { _group(false); });
    button(controls, tr("Rename"), "actionLayoutRenameGroup", [this] { _group(true); });
    button(controls, tr("Delete"), "actionLayoutDeleteGroup", [this] { _remove(); });
    controls->addStretch();
    button(controls, tr("Up"), "actionLayoutUp", [this] { _move(-1); });
    button(controls, tr("Down"), "actionLayoutDown", [this] { _move(1); });
    right->addLayout(controls);
    panes->addLayout(right, 1);
    layout->addLayout(panes);
    layout->addWidget(new QLabel(tr("Preview"), this));
    _preview = new QToolBar(this);
    _preview->setObjectName("actionLayoutPreview");
    _preview->setMovable(false);
    _preview->setMinimumHeight(44);
    _preview->setStyleSheet(
        "QToolBar { border: 1px solid palette(midlight); border-radius: 3px; padding: 5px; background: palette(base); }");
    ToolbarStyle::install(_preview);
    const int size = target == "toolbar/main" ? 24 : 16;
    _preview->setIconSize(QSize(size, size));
    _preview->setToolButtonStyle(Qt::ToolButtonIconOnly);
    layout->addWidget(_preview);
    _adapter = new ToolbarActionContainer(_preview, this);
    if (_target.startsWith("menu/") || _target.startsWith("context/"))
    {
        _preview->hide();
        _menuPreview = new MenuActionContainer("preview", tr("Menu preview"), this);
        _menuButton  = new QPushButton(tr("Open menu preview"), this);
        _menuButton->setObjectName("actionLayoutMenuPreview");
        _menuButton->setMenu(_menuPreview->menu());
        layout->addWidget(_menuButton);
    }
    auto* explanation = new QLabel(tr("Separators appear automatically between non-empty groups."), this);
    explanation->setWordWrap(true);
    explanation->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(explanation);
    auto shortcut = [this](const QKeySequence& key, const std::function<void()>& operation) {
        auto* binding = new QShortcut(key, _tree);
        binding->setContext(Qt::WidgetWithChildrenShortcut);
        connect(binding, &QShortcut::activated, this, operation);
    };
    shortcut(QKeySequence(Qt::ALT | Qt::Key_Up), [this] { _move(-1); });
    shortcut(QKeySequence(Qt::ALT | Qt::Key_Down), [this] { _move(1); });
    shortcut(QKeySequence(Qt::Key_Delete), [this] { _remove(); });
    shortcut(QKeySequence(Qt::Key_F2), [this] { _group(true); });
    shortcut(QKeySequence(Qt::ALT | Qt::Key_H), [this] {
        auto* item = _tree->currentItem();
        if (!item)
        {
            return;
        }
        int index = _tree->indexOfTopLevelItem(item->parent() ? item->parent() : item);
        _edit([=](QVariantList& groups) {
            auto group      = groups[index].toMap();
            group["hidden"] = !group["hidden"].toBool();
            groups[index]   = group;
        });
    });

    _undo      = new QUndoStack(this);
    auto* undo = new QShortcut(QKeySequence::Undo, this);
    undo->setContext(Qt::WidgetWithChildrenShortcut);
    connect(undo, &QShortcut::activated, _undo, &QUndoStack::undo);
    auto* redo = new QShortcut(QKeySequence::Redo, this);
    redo->setContext(Qt::WidgetWithChildrenShortcut);
    connect(redo, &QShortcut::activated, _undo, &QUndoStack::redo);
    connect(_search, &QLineEdit::textChanged, this, [this] { _refresh(); });
    connect(_catalog, &QTreeWidget::itemDoubleClicked, this, [this] { _add(); });
    connect(&_layouts, &ActionLayouts::changed, this, [this] { _refresh(); });
    connect(_tree, &QTreeWidget::currentItemChanged, this, [this] { _controls(); });
    connect(_catalog, &QTreeWidget::currentItemChanged, this, [this] { _controls(); });
    shortcut(QKeySequence(Qt::SHIFT | Qt::Key_F10), [this] {
        if (auto* current = _tree->currentItem())
        {
            emit _tree->customContextMenuRequested(_tree->visualItemRect(current).center());
        }
    });
    _tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint& point) {
        auto* item = _tree->itemAt(point);
        if (!item)
        {
            return;
        }
        _tree->setCurrentItem(item);
        QMenu      menu(this);
        const auto snapshot = _groups();
        auto*      group    = item->parent() ? item->parent() : item;
        int        index    = _tree->indexOfTopLevelItem(group);
        menu.addAction(snapshot.at(index).toMap().value("hidden").toBool() ? tr("Show group") : tr("Hide group"),
                       this,
                       [this, index, snapshot] {
                           if (_groups() != snapshot)
                           {
                               return;
                           }
                           _edit([index](QVariantList& groups) {
                               auto g        = groups[index].toMap();
                               g["hidden"]   = !g.value("hidden").toBool();
                               groups[index] = g;
                           });
                       });
        if (item->parent())
        {
            auto* move = menu.addMenu(tr("Move to group"));
            for (int i = 0; i < _tree->topLevelItemCount(); ++i)
            {
                if (i != index)
                {
                    const QString commandId = item->data(0, Qt::UserRole).toString();
                    move->addAction(_tree->topLevelItem(i)->text(0), this, [this, index, i, commandId, snapshot] {
                        if (_groups() != snapshot)
                        {
                            return;
                        }
                        const QString id = commandId;
                        _edit([=](QVariantList& groups) {
                            auto from = groups[index].toMap();
                            auto ids  = from["actions"].toStringList();
                            ids.removeAll(id);
                            from["actions"] = ids;
                            groups[index]   = from;
                            auto to         = groups[i].toMap();
                            ids             = to["actions"].toStringList();
                            ids.append(id);
                            to["actions"] = ids;
                            groups[i]     = to;
                        });
                    });
                }
            }
        }
        menu.exec(_tree->viewport()->mapToGlobal(point));
    });
    tree->dropped = [this](QTreeWidgetItem* item, QTreeWidgetItem* destination, int row) {
        int to = _tree->indexOfTopLevelItem(destination);
        if (item->treeWidget() == _catalog)
        {
            if (!item->parent())
            {
                return;
            }
            const QString id = item->data(0, Qt::UserRole).toString();
            _edit([=](QVariantList& groups) {
                for (const auto& group : groups)
                {
                    if (group.toMap()["actions"].toStringList().contains(id))
                    {
                        return;
                    }
                }
                auto group = groups[to].toMap();
                auto ids   = group["actions"].toStringList();
                ids.insert(row < 0 ? ids.size() : qMin(qsizetype(row), ids.size()), id);
                group["actions"] = ids;
                groups[to]       = group;
            });
            return;
        }
        int from  = _tree->indexOfTopLevelItem(item->parent() ? item->parent() : item);
        int child = item->parent() ? item->parent()->indexOfChild(item) : -1;
        _edit([=](QVariantList& groups) {
            if (child < 0)
            {
                groups.move(from, to);
                return;
            }
            auto    source    = groups[from].toMap();
            auto    ids       = source["actions"].toStringList();
            QString id        = ids.takeAt(child);
            source["actions"] = ids;
            groups[from]      = source;
            auto target       = groups[to].toMap();
            ids               = target["actions"].toStringList();
            ids.insert(row < 0 ? ids.size() : qMin(qsizetype(row - (from == to && child < row ? 1 : 0)), ids.size()),
                       id);
            target["actions"] = ids;
            groups[to]        = target;
        });
    };
    _refresh();
}
QVariant ActionLayoutEditor::value() const
{
    return _value;
}
void ActionLayoutEditor::commitBaseline()
{
    _undo->clear();
}
void ActionLayoutEditor::setValue(const QVariant& value)
{
    _value = value;
    _undo->clear();
    _refresh();
}
QVariantList ActionLayoutEditor::_groups() const
{
    auto          groups = _layouts.resolve(_target, _value);
    QSet<QString> assigned;
    for (const auto& item : groups)
    {
        assigned.insert(item.toMap().value("id").toString());
    }
    for (const auto& item : _layouts.defaults(_target))
    {
        auto system = item.toMap();
        if (!assigned.contains(system.value("id").toString()))
        {
            system["actions"] = QVariantList {};
            groups.append(system);
        }
    }
    return groups;
}
void ActionLayoutEditor::_edit(const std::function<void(QVariantList&)>& edit)
{
    auto       groups   = _groups();
    const auto original = groups;
    edit(groups);
    if (groups == original)
    {
        return;
    }
    for (auto& value : groups)
    {
        auto group       = value.toMap();
        group["actions"] = group.value("actions").toList();
        if (!group.value("hidden").toBool())
        {
            group.remove("hidden");
        }
        for (const auto& item : _layouts.defaults(_target))
        {
            const auto system = item.toMap();
            if (group.value("id") == system.value("id") && group.value("title") == system.value("title"))
            {
                group.remove("title");
            }
        }
        value = group;
    }
    auto candidate      = _value.toMap();
    candidate["groups"] = groups;
    QVariant next       = candidate;
    if (next == _value || !_layouts.validate(_target, next).isEmpty())
    {
        return;
    }
    QVariant previous = _value;
    QString  selection;
    if (auto* item = _tree->currentItem())
    {
        selection = item->data(0, Qt::UserRole).toString();
    }
    _undo->push(new DraftCommand([this, previous, next, selection](bool forward) {
        _selection = selection;
        _value     = forward ? next : previous;
        _refresh();
        emit valueChanged();
    }));
}
void ActionLayoutEditor::_refresh()
{
    if (static_cast<LayoutTree*>(_tree)->dragging || static_cast<LayoutTree*>(_catalog)->dragging
        || (_menuPreview && _menuPreview->menu()->isVisible()))
    {
        QTimer::singleShot(100, this, [this] { _refresh(); });
        return;
    }
    QSet<QString> collapsed;
    for (int i = 0; i < _tree->topLevelItemCount(); ++i)
    {
        if (!_tree->topLevelItem(i)->isExpanded())
        {
            collapsed.insert(_tree->topLevelItem(i)->data(0, Qt::UserRole).toString());
        }
    }
    const QString catalogSelection = _catalog->currentItem() ?
                                         _catalog->currentItem()->data(0, Qt::UserRole).toString() :
                                         QString();
    QString       selected;
    if (auto* item = _tree->currentItem())
    {
        selected = item->data(0, Qt::UserRole).toString();
    }
    if (!_selection.isEmpty())
    {
        selected = _selection;
        _selection.clear();
    }
    _tree->clear();
    _catalog->clear();
    _adapter->clear();
    if (_menuPreview)
    {
        _menuPreview->clear();
    }
    qDeleteAll(findChildren<QAction*>("layoutSample", Qt::FindDirectChildrenOnly));
    QSet<QString> assigned;
    const auto    groups = _groups();
    for (const auto& value : groups)
    {
        auto    group = value.toMap();
        QString id    = group["id"].toString();
        auto    ids   = group["actions"].toStringList();
        QString title = group.value("title", id).toString();
        auto*   root  = new QTreeWidgetItem(_tree,
                                            {tr("%1 (%2)%3")
                                                 .arg(title)
                                                 .arg(ids.size())
                                                 .arg(group["hidden"].toBool() ? tr(" — hidden") : QString())});
        root->setData(0, Qt::UserRole, id);
        root->setExpanded(!collapsed.contains(id));
        root->setText(1, QString::fromUtf8("⠿"));
        root->setToolTip(1, tr("Drag to reorder group"));
        auto font = root->font(0);
        font.setBold(true);
        root->setFont(0, font);
        root->setData(0, SettingsTreeDelegate::GroupRole, true);
        root->setData(1, SettingsTreeDelegate::GroupRole, true);
        _adapter->addGroup(id);
        if (_menuPreview)
        {
            _menuPreview->addGroup(id);
            if (id == "recent" && (_target == "menu/file" || _target == "menu/session"))
            {
                const auto caption = _target == "menu/file" ? tr("Recent workspaces") : tr("Recent sessions");
                root->setText(0, caption + tr(" (managed automatically)"));
                auto* recent = new QAction(caption, this);
                recent->setObjectName("layoutSample");
                recent->setEnabled(false);
                _menuPreview->addAction(recent, id);
            }
        }
        if (id == selected)
        {
            _tree->setCurrentItem(root);
        }
        for (const auto& commandId : ids)
        {
            assigned.insert(commandId);
            auto* command = _commands.find(commandId);
            auto* item    = new QTreeWidgetItem(root,
                                                {command ? actionCaption(command->text()) :
                                                           tr("%1 (unavailable)").arg(commandId)});
            item->setData(0, Qt::UserRole, commandId);
            item->setToolTip(0, command ? commandId : tr("Provider unavailable; placement is retained."));
            if (command)
            {
                item->setIcon(0, command->icon());
            }
            if (commandId == selected)
            {
                _tree->setCurrentItem(item);
            }
            if (command && !group["hidden"].toBool())
            {
                auto* action = new QAction(command->icon(), command->text(), this);
                action->setObjectName("layoutSample");
                action->setToolTip(actionCaption(command->text()));
                _adapter->addAction(action, id);
                if (_menuPreview)
                {
                    auto* menuAction = new QAction(command->icon(), command->text(), this);
                    menuAction->setObjectName("layoutSample");
                    const QString shortcut = command->shortcut().toString(QKeySequence::NativeText);
                    if (!shortcut.isEmpty())
                    {
                        menuAction->setText(command->text() + "\t" + shortcut);
                    }
                    _menuPreview->addAction(menuAction, id);
                }
            }
        }
    }
    if (_menuPreview)
    {
        const auto addSample = [this](const QString& name) {
            _menuPreview->addGroup("reserved");
            auto* sample = new QAction(name, this);
            sample->setObjectName("layoutSample");
            sample->setEnabled(false);
            _menuPreview->addAction(sample, "reserved");
        };
        if (_target.startsWith("context/"))
        {
            addSample(tr("Customize…"));
        }
        else if (_target == "menu/tools")
        {
            bool shown = false;
            for (const auto& item : groups)
            {
                const auto g = item.toMap();
                if (!g.value("hidden").toBool() && g.value("actions").toStringList().contains("Application.Settings"))
                {
                    shown = true;
                }
            }
            if (!shown)
            {
                addSample(tr("Settings…"));
            }
        }
        else if (_menuPreview->menu()->actions().isEmpty())
        {
            addSample(tr("No visible actions"));
        }
    }
    if (!_tree->currentItem() && _tree->topLevelItemCount() > 0)
    {
        _tree->setCurrentItem(_tree->topLevelItem(0));
    }
    if (_preview->actions().isEmpty())
    {
        auto* hint = new QAction(tr("No visible actions"), this);
        hint->setObjectName("layoutSample");
        hint->setEnabled(false);
        _preview->addAction(hint);
    }
    QMap<QString, QTreeWidgetItem*> categories;
    for (const auto& id : _layouts.commands(_target))
    {
        auto* command = _commands.find(id);
        if (!command)
        {
            continue;
        }
        QString text     = actionCaption(command->text());
        QString shortcut = command->shortcut().toString();
        QString search   = _search->text();
        if (!(text + id + shortcut).contains(search, Qt::CaseInsensitive))
        {
            continue;
        }
        QString category = id.section('.', 0, 0);
        auto*   root     = categories.value(category);
        if (!root)
        {
            root = new QTreeWidgetItem(_catalog, {category});
            root->setFlags(Qt::ItemIsEnabled);
            root->setExpanded(true);
            categories.insert(category, root);
        }
        auto* item = new QTreeWidgetItem(root, {text});
        item->setData(0, Qt::UserRole, id);
        item->setIcon(0, command->icon());
        item->setToolTip(0, id + " " + shortcut);
        if (id == catalogSelection)
        {
            _catalog->setCurrentItem(item);
        }
        if (assigned.contains(id))
        {
            item->setText(1, QString::fromUtf8("✓"));
            item->setData(0, SettingsTreeDelegate::AssignedRole, true);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        }
    }
    if (auto* count = findChild<QLabel*>("actionLayoutCount"))
    {
        count->setText(tr("%1 actions").arg(assigned.size()));
    }
    _controls();
}
void ActionLayoutEditor::_controls()
{
    auto* item      = _tree->currentItem();
    auto* available = _catalog->currentItem();
    bool  assigned  = false;
    if (available)
    {
        for (const auto& group : _groups())
        {
            if (group.toMap()["actions"].toStringList().contains(available->data(0, Qt::UserRole).toString()))
            {
                assigned = true;
            }
        }
    }
    auto enabled = [this](const char* name, bool value) {
        if (auto* button = findChild<QPushButton*>(name))
        {
            button->setEnabled(value);
        }
    };
    const int row   = item ? (item->parent() ? item->parent()->indexOfChild(item) : _tree->indexOfTopLevelItem(item)) :
                             -1;
    const int count = item ? (item->parent() ? item->parent()->childCount() : _tree->topLevelItemCount()) : 0;
    enabled("actionLayoutAdd", item && available && available->parent() && !assigned);
    enabled("actionLayoutRemove", item && item->parent());
    enabled("actionLayoutRenameGroup", item);
    enabled("actionLayoutDeleteGroup",
            item && !item->parent() && item->data(0, Qt::UserRole).toString().startsWith("user."));
    enabled("actionLayoutUp", row > 0);
    enabled("actionLayoutDown", row >= 0 && row + 1 < count);
}
void ActionLayoutEditor::_add()
{
    auto* source      = _catalog->currentItem();
    auto* destination = _tree->currentItem();
    if (!source || !source->parent() || !destination)
    {
        return;
    }
    QString id    = source->data(0, Qt::UserRole).toString();
    int     row   = destination->parent() ? destination->parent()->indexOfChild(destination) + 1 : -1;
    int     group = _tree->indexOfTopLevelItem(destination->parent() ? destination->parent() : destination);
    _edit([=](QVariantList& groups) {
        for (const auto& g : groups)
        {
            if (g.toMap()["actions"].toStringList().contains(id))
            {
                return;
            }
        }
        auto g   = groups[group].toMap();
        auto ids = g["actions"].toStringList();
        ids.insert(row < 0 ? ids.size() : row, id);
        g["actions"]  = ids;
        groups[group] = g;
    });
}
void ActionLayoutEditor::_remove()
{
    auto* item = _tree->currentItem();
    if (!item)
    {
        return;
    }
    const auto snapshot = _groups();
    int        group    = _tree->indexOfTopLevelItem(item->parent() ? item->parent() : item);
    int        row      = item->parent() ? item->parent()->indexOfChild(item) : -1;
    if (row < 0)
    {
        if (!item->data(0, Qt::UserRole).toString().startsWith("user."))
        {
            return;
        }
        QStringList names;
        for (int i = 0; i < item->childCount(); ++i)
        {
            names.append(item->child(i)->text(0));
        }
        if (!names.isEmpty()
            && QMessageBox::question(this, tr("Delete group"), tr("Remove these placements?\n%1").arg(names.join('\n')))
                   != QMessageBox::Yes)
        {
            return;
        }
    }
    if (_groups() != snapshot)
    {
        return;
    }
    _edit([=](QVariantList& groups) {
        if (row < 0)
        {
            groups.removeAt(group);
            return;
        }
        auto g   = groups[group].toMap();
        auto ids = g["actions"].toStringList();
        ids.removeAt(row);
        g["actions"]  = ids;
        groups[group] = g;
    });
}
void ActionLayoutEditor::_move(int offset)
{
    auto* item = _tree->currentItem();
    if (!item)
    {
        return;
    }
    int group = _tree->indexOfTopLevelItem(item->parent() ? item->parent() : item);
    int row   = item->parent() ? item->parent()->indexOfChild(item) : -1;
    _edit([=](QVariantList& groups) {
        if (row < 0)
        {
            if (group + offset >= 0 && group + offset < groups.size())
            {
                groups.move(group, group + offset);
            }
            return;
        }
        auto g   = groups[group].toMap();
        auto ids = g["actions"].toStringList();
        if (row + offset >= 0 && row + offset < ids.size())
        {
            ids.move(row, row + offset);
        }
        g["actions"]  = ids;
        groups[group] = g;
    });
}
void ActionLayoutEditor::_group(bool rename)
{
    auto* item = _tree->currentItem();
    if (rename && !item)
    {
        return;
    }
    if (item && item->parent())
    {
        item = item->parent();
    }
    const auto snapshot = _groups();
    int        index    = item ? _tree->indexOfTopLevelItem(item) : -1;
    bool       ok       = false;
    QString    title    = QInputDialog::getText(this,
                                                rename ? tr("Rename group") : tr("Add group"),
                                                tr("Group title"),
                                                QLineEdit::Normal,
                                                QString(),
                                                &ok)
                              .trimmed();
    if (!ok || title.isEmpty() || _groups() != snapshot)
    {
        return;
    }
    _edit([=](QVariantList& groups) {
        for (const auto& g : groups)
        {
            if (g.toMap()["title"].toString().compare(title, Qt::CaseInsensitive) == 0)
            {
                return;
            }
        }
        if (rename)
        {
            auto g        = groups[index].toMap();
            g["title"]    = title;
            groups[index] = g;
        }
        else
        {
            groups.append(QVariantMap {
                {     "id", "user." + QUuid::createUuid().toString(QUuid::WithoutBraces)},
                {  "title",                                                        title},
                {"actions",                                               QVariantList()}
            });
        }
    });
}
