#pragma once
#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
class ProcessorRegistry;
class SettingsWidgetRegistry;
class ProcessorFavorites;
class TerminalProcessingPanel;

/** A disconnected panel. Its only output is the enclosing settings draft. */
class LineflowSettingsEditor final : public SettingsFieldEditor
{
public:
    LineflowSettingsEditor(ProcessorRegistry&      registry,
                           SettingsWidgetRegistry& editors,
                           ProcessorFavorites*     favorites,
                           const QString&          directory,
                           QWidget*                parent);
    QVariant                 value() const override;
    void                     setValue(const QVariant& value) override;
    QString                  inputError() const override;
    TerminalProcessingPanel* panel() const;

private:
    QVariantMap              _value;
    TerminalProcessingPanel* _panel;
};
