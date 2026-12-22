#include "MenuLayouts.h"

#include <QApplication>
#include <QMenu>
#include <QSet>
#include <QTimer>
#include <Termaster/Core/ActionLayouts.h>
#include <Termaster/Core/CommandRegistry.h>
#include <Termaster/Core/Gui/Action/MenuActionContainer.h>
#include <utility>

MenuLayouts::MenuLayouts(ActionLayouts& layouts, CommandRegistry& commands, QObject* owner) :
    QObject(owner), _layouts(layouts), _commands(commands)
{
    connect(&_layouts, &ActionLayouts::changed, this, [this] { _schedule(); });
}

void MenuLayouts::bind(ActionContainer& root, Reader reader)
{
    _reader = std::move(reader);
    _bind(root, false);
}

void MenuLayouts::bindSecondary(ActionContainer& root)
{
    _bind(root, true);
}

void MenuLayouts::_bind(ActionContainer& root, bool secondary)
{
    for (const auto& name : {"file", "edit", "view", "session", "terminal", "tools", "help"})
    {
        auto* menu = root.findMenu(QStringLiteral("/") + QString::fromLatin1(name));
        if (!menu)
        {
            continue;
        }
        bool alreadyBound = false;
        for (const auto& existing : std::as_const(_bindings))
        {
            alreadyBound |= existing.menu == menu;
        }
        if (alreadyBound)
        {
            continue;
        }
        Binding binding;
        binding.secondary = secondary;
        if (auto* adapter = dynamic_cast<ActionContainerAdapter*>(&root))
        {
            binding.window = adapter->widget()->window();
        }
        binding.menu   = menu;
        binding.target = QStringLiteral("menu/") + QString::fromLatin1(name);
        _capture(binding);
        _bindings.append(binding);
        if (auto* native = dynamic_cast<MenuActionContainer*>(menu))
        {
            native->menu()->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(native->menu(),
                    &QWidget::customContextMenuRequested,
                    this,
                    [this, target = binding.target, widget = QPointer<QMenu>(native->menu())](const QPoint& point) {
                        if (!widget || !_customize)
                        {
                            return;
                        }
                        QMenu popup(widget);
                        auto* customize = popup.addAction(tr("Customize…"));
                        if (popup.exec(widget->mapToGlobal(point)) == customize && _customize)
                        {
                            _customize(target);
                        }
                    });
        }
        connect(menu, &ActionContainer::changed, this, [this, menu] {
            if (!_updating)
            {
                for (auto& binding : _bindings)
                {
                    if (binding.menu == menu)
                    {
                        binding.dirty = true;
                    }
                }
                _schedule();
            }
        });
    }
    refresh();
}

void MenuLayouts::_schedule()
{
    if (_updating || _scheduled)
    {
        return;
    }
    _scheduled = true;
    QTimer::singleShot(0, this, [this] {
        _scheduled = false;
        refresh();
    });
}

void MenuLayouts::_capture(Binding& binding)
{
    auto* menu = binding.menu.data();
    if (!menu)
    {
        return;
    }
    for (const auto& group : menu->groups())
    {
        qsizetype position = -1;
        for (qsizetype index = 0; index < binding.factory.size(); ++index)
        {
            if (binding.factory[index].toMap().value("id").toString() == group)
            {
                position = index;
                break;
            }
        }
        // Custom groups belong to the projection, never to the factory declaration.
        if (group.startsWith("user.") || group == QStringLiteral("recovery"))
        {
            continue;
        }
        if (position < 0)
        {
            binding.factory.append(QVariantMap {
                {     "id",                                  group},
                {  "title", group.left(1).toUpper() + group.mid(1)},
                {"actions",                        QVariantList {}}
            });
            position = binding.factory.size() - 1;
        }
        auto definition = binding.factory[position].toMap();
        auto ids        = definition.value("actions").toList();
        for (auto* action : menu->actions(group))
        {
            auto id = action->objectName();
            if (id.isEmpty())
            {
                for (auto* command : _commands.commands())
                {
                    if (command->actions().contains(action))
                    {
                        id = command->name();
                        break;
                    }
                }
            }
            if (id.isEmpty() || !_commands.find(id) || binding.actions.value(id) == action)
            {
                continue;
            }
            binding.actions.insert(id, action);
            if (!ids.contains(id))
            {
                ids.append(id);
            }
        }
        definition.insert("actions", ids);
        binding.factory[position] = definition;
    }
    for (auto& value : binding.factory)
    {
        auto definition = value.toMap();
        auto ids        = definition.value("actions").toList();
        ids.removeIf([&binding](const QVariant& id) { return binding.actions.value(id.toString()).isNull(); });
        definition.insert("actions", ids);
        value = definition;
    }
    if (binding.target == "menu/terminal")
    {
        for (const auto& id : _layouts.commands(binding.target))
        {
            if (binding.actions.value(id) || _layouts.owner(id).isEmpty())
            {
                continue;
            }
            for (auto* candidate : _commands.find(id)->actions())
            {
                if (candidate->objectName() == id && candidate->parent() == binding.window)
                {
                    binding.actions.insert(id, candidate);
                    binding.dirty = true;
                    break;
                }
            }
        }
    }
    if (!binding.secondary && _layouts.defaults(binding.target) != binding.factory)
    {
        _layouts.define(binding.target, binding.factory);
    }
}

void MenuLayouts::refresh()
{
    if (_updating)
    {
        return;
    }
    // Native popup tracking must finish before changing any menu projection.
    if (QApplication::activePopupWidget())
    {
        if (!_scheduled)
        {
            _scheduled = true;
            QTimer::singleShot(100, this, [this] {
                _scheduled = false;
                refresh();
            });
        }
        return;
    }
    _updating = true;
    _bindings.removeIf([](const Binding& binding) { return binding.menu.isNull(); });
    for (auto& binding : _bindings)
    {
        _capture(binding);
        _apply(binding);
    }
    _updating = false;
}

void MenuLayouts::_apply(Binding& binding)
{
    auto* menu = binding.menu.data();
    if (!menu)
    {
        return;
    }
    const auto groups = _layouts.resolve(binding.target, _reader ? _reader(binding.target) : QVariant {});
    if (!binding.dirty && binding.applied == groups)
    {
        return;
    }
    binding.applied = groups;
    binding.dirty   = false;

    for (auto it = binding.actions.cbegin(); it != binding.actions.cend(); ++it)
    {
        if (binding.secondary && !_layouts.commands(binding.target).contains(it.key()))
        {
            continue;
        }
        if (it.value())
        {
            menu->removeAction(it.value());
        }
    }
    QSet<QString> retained;
    for (const auto& value : groups)
    {
        retained.insert(value.toMap().value("id").toString());
    }
    for (const auto& group : menu->groups())
    {
        if (group.startsWith("user.") && !retained.contains(group) && menu->itemCount(group) == 0)
        {
            menu->removeGroup(group);
        }
    }
    QSet<QString> placed;
    qsizetype     index = 0;
    for (const auto& value : groups)
    {
        const auto group = value.toMap();
        const auto id    = group.value("id").toString();
        if (menu->groupIndex(id) < 0)
        {
            menu->addGroup(id);
        }
        menu->moveGroup(id, index++);
        if (group.value("hidden").toBool())
        {
            continue;
        }
        for (const auto& command : group.value("actions").toList())
        {
            auto action = binding.actions.value(command.toString());
            if (action)
            {
                menu->addAction(action, id);
                placed.insert(command.toString());
            }
        }
    }
    if (binding.target == QStringLiteral("menu/tools") && !placed.contains("Application.Settings"))
    {
        auto action = binding.actions.value("Application.Settings");
        if (action)
        {
            const QString recovery = QStringLiteral("recovery");
            if (menu->groupIndex(recovery) < 0)
            {
                menu->addGroup(recovery);
            }
            menu->addAction(action, recovery);
        }
    }
}

void MenuLayouts::setCustomize(std::function<void(const QString&)> callback)
{
    _customize = std::move(callback);
}
