#pragma once
#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
#include <functional>
class CommandRegistry;
class ActionLayouts;
class QTreeWidget;
class QLineEdit;
class QToolBar;
class ToolbarActionContainer;
class MenuActionContainer;
class QPushButton;
class QUndoStack;
class QTreeWidgetItem;
/** Isolated grouped presentation draft. Preview actions never borrow command callbacks. */
class ActionLayoutEditor final : public SettingsFieldEditor
{
    Q_OBJECT
public:
    ActionLayoutEditor(CommandRegistry& commands,
                       ActionLayouts&   layouts,
                       const QString&   target,
                       QWidget*         parent = nullptr);
    QVariant    value() const override;
    void        setValue(const QVariant& value) override;
    Q_SLOT void commitBaseline();

private:
    CommandRegistry&        _commands;
    ActionLayouts&          _layouts;
    QString                 _target;
    QVariant                _value;
    QTreeWidget*            _catalog;
    QTreeWidget*            _tree;
    QLineEdit*              _search;
    QToolBar*               _preview;
    ToolbarActionContainer* _adapter;
    QUndoStack*             _undo;
    MenuActionContainer*    _menuPreview = nullptr;
    QPushButton*            _menuButton  = nullptr;
    QString                 _selection;
    QVariantList            _groups() const;
    void                    _refresh();
    void                    _controls();
    void                    _edit(const std::function<void(QVariantList&)>& edit);
    void                    _add();
    void                    _remove();
    void                    _move(int offset);
    void                    _group(bool rename);
};
