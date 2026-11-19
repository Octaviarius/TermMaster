#pragma once

#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
#include <Termaster/Core/SettingsSchema.h>

class PathInput;

/** Settings draft adapter; untouched variants retain their original type and value. */
class PathEditor final : public SettingsFieldEditor
{
public:
    explicit PathEditor(const SettingsSchema::Field& field, QWidget* parent = nullptr);
    QVariant value() const override;
    void     setValue(const QVariant& value) override;

private:
    PathInput* _input;
    QVariant   _value;
    bool       _untouched = true;
};
