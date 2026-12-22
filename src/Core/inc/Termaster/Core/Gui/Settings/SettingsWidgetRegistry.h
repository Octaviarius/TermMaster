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
    enum class IconRole
    {
        Category,
        Page
    };
    static constexpr int iconSize = 20;

    using Factory = std::function<SettingsFieldEditor*(const SettingsSchema::Field&, QWidget*)>;
    void  registerIcon(const QString& owner, const QString& name, const QIcon& icon);
    void  removeIcons(const QString& owner);
    QIcon navigationIcon(const QString& owner, const QString& id, const QString& name, IconRole role) const;

    explicit SettingsWidgetRegistry(QObject* parent = nullptr);
    void                 checkWidget(const QString& name) const;
    void                 registerWidget(const QString& name, Factory factory);
    void                 registerPageBody(const QString& name, Factory factory);
    void                 registerPluginWidget(const QString&             name,
                                              PluginHost::EditorFactory  factory,
                                              PluginHost::SettingsWidget kind = PluginHost::SettingsWidget::Editor);
    SettingsFieldEditor* createBody(class SettingsFormModel& model, const QStringList& keys, QWidget* parent);
    bool                 isPageBody(const QString& name) const;
    bool                 inUse(const QString& name) const;
    bool                 unregisterWidget(const QString& name);
    SettingsFieldEditor* create(const SettingsSchema::Field& field, QWidget* parent);

private:
    QHash<QString, QHash<QString, QIcon>>                _icons;
    QSet<QString>                                        _bodies;
    QHash<QString, Factory>                              _factories;
    QHash<QString, QList<QPointer<SettingsFieldEditor>>> _live;
};
