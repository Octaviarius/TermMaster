#pragma once
#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
#include <Termaster/Core/SettingsRegistry.h>

namespace SettingsPages
{
void                                  install(SettingsRegistry& registry);
std::shared_ptr<const SettingsSchema> general(const QVariantMap& titles);
std::shared_ptr<const SettingsSchema> connection(const QString&    type,
                                                 const QString&    title,
                                                 const QByteArray& descriptor);
} // namespace SettingsPages

/** Opens an existing domain editor. This action never submits a preference. */
class SettingsActionEditor final : public SettingsFieldEditor
{
public:
    SettingsActionEditor(const QString& title, std::function<void()> invoke, QWidget* parent);
    QVariant value() const override;
    void     setValue(const QVariant&) override;
};
