#pragma once
#include <QMap>
#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
#include <Termaster/Core/SettingsSchema.h>
class CommandRegistry;
class ActionLayouts;
class ActionLayoutEditor;
class QComboBox;
class QStackedWidget;
class QCheckBox;
/** Page-scoped drafts; changing the picker never reconstructs an editor. */
class ActionLayoutPage final : public SettingsFieldEditor
{
    Q_OBJECT
public:
    ActionLayoutPage(CommandRegistry&             commands,
                     ActionLayouts&               layouts,
                     const SettingsSchema::Field& field,
                     QWidget*                     parent = nullptr);
    QVariant           value() const override;
    void               setValue(const QVariant& value) override;
    static QString     path(const QString& target);
    static QStringList targets();
    bool               confirmReset();
    bool               selectTarget(const QString& target);
    Q_SLOT void        commitBaseline();

private:
    QMap<QString, ActionLayoutEditor*> _editors;
    QVariantMap                        _values;
    QComboBox*                         _picker;
    QStackedWidget*                    _stack;
    QCheckBox*                         _mainVisible = nullptr;
};
