#pragma once
#include <QHash>
#include <QPointer>
#include <QSet>
#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
#include <Termaster/Core/Plugin/PluginHost.h>
#include <Termaster/Core/SettingsSchema.h>
#include <functional>

/** Factories must remain loaded until all their editors have been destroyed. */
class SettingsWidgetRegistry : public QObject
{
    Q_OBJECT
public:
    using Factory = std::function<SettingsFieldEditor*(const SettingsSchema::Field&, QWidget*)>;
    explicit SettingsWidgetRegistry(QObject* parent = nullptr);
    void                 checkWidget(const QString& name) const;
    void                 registerWidget(const QString& name, Factory factory);
    void                 registerPluginWidget(const QString&             name,
                                              PluginHost::EditorFactory  factory,
                                              PluginHost::SettingsWidget kind = PluginHost::SettingsWidget::Editor);
    SettingsFieldEditor* createBody(class SettingsFormModel& model, const QStringList& keys, QWidget* parent);
    bool                 isPageBody(const QString& name) const;
    bool                 inUse(const QString& name) const;
    bool                 unregisterWidget(const QString& name);
    SettingsFieldEditor* create(const SettingsSchema::Field& field, QWidget* parent);

private:
    QSet<QString>                                        _bodies;
    QHash<QString, Factory>                              _factories;
    QHash<QString, QList<QPointer<SettingsFieldEditor>>> _live;
};
