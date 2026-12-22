#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QVariant>
#include <Termaster/Core/ActionContainer.h>
#include <functional>

class ActionLayouts;
class CommandRegistry;

/** Projects application menu layouts while retaining host-owned submenu objects. */
class MenuLayouts final : public QObject
{
public:
    using Reader = std::function<QVariant(const QString&)>;

    explicit MenuLayouts(ActionLayouts& layouts, CommandRegistry& commands, QObject* owner = nullptr);
    void bind(ActionContainer& root, Reader reader);
    void bindSecondary(ActionContainer& root);
    void refresh();
    void setCustomize(std::function<void(const QString&)> callback);

private:
    struct Binding
    {
        QPointer<QObject>                 window;
        QPointer<ActionContainer>         menu;
        QString                           target;
        QVariantList                      factory;
        bool                              secondary = false;
        bool                              dirty     = true;
        QVariantList                      applied;
        QHash<QString, QPointer<QAction>> actions;
    };

    ActionLayouts&                      _layouts;
    CommandRegistry&                    _commands;
    std::function<void(const QString&)> _customize;
    Reader                              _reader;
    QList<Binding>                      _bindings;
    bool                                _updating  = false;
    bool                                _scheduled = false;

    void _bind(ActionContainer& root, bool secondary);
    void _schedule();
    void _capture(Binding& binding);
    void _apply(Binding& binding);
};
