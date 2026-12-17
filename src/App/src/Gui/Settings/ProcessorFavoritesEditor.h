#pragma once

#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
#include <Termaster/Core/Settings.h>

class ProcessorRegistry;
class ProcessorFavorites;
class QListWidget;

class ProcessorFavoritesEditor final : public SettingsFieldEditor
{
public:
    /** The registry outlives the dialog. */
    ProcessorFavoritesEditor(ProcessorRegistry& registry, QWidget* parent);
    QVariant value() const override;
    void     setValue(const QVariant& value) override;

private:
    ProcessorRegistry& _registry;
    QListWidget*       _list;
    QStringList        _ids;
    void               _refresh();
};

/** Stages shared favorites separately from workspace settings and processor documents. */
class ProcessorFavoritesDraft final
{
public:
    explicit ProcessorFavoritesDraft(ProcessorFavorites& owner);
    Settings::Node node();
    bool           apply(ProcessorFavorites& owner, QString* error);

private:
    Settings    _settings {QString {}};
    QStringList _baseline;
};
