#include "ProcessorFavoritesEditor.h"

#include "../Processing/ProcessorFavorites.h"

#include <QListWidget>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <Termaster/Core/Processing/ProcessorRegistry.h>

ProcessorFavoritesEditor::ProcessorFavoritesEditor(ProcessorRegistry& registry, QWidget* parent) :
    SettingsFieldEditor(parent), _registry(registry), _list(new QListWidget(this))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    _list->setObjectName("processorFavorites");
    _list->setAccessibleName(tr("Favorite processors"));
    _list->setMinimumHeight(190);
    layout->addWidget(_list);
    connect(_list, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        const auto id = item->data(Qt::UserRole).toString();
        if (item->checkState() == Qt::Checked)
        {
            _ids.append(id);
        }
        else
        {
            _ids.removeAll(id);
        }
        emit valueChanged();
    });
    connect(&registry, &ProcessorRegistry::changed, this, &ProcessorFavoritesEditor::_refresh);
}

QVariant ProcessorFavoritesEditor::value() const
{
    QVariantList result;
    for (const auto& id : _ids)
    {
        result.append(id);
    }
    return result;
}

void ProcessorFavoritesEditor::setValue(const QVariant& value)
{
    if (_ids == value.toStringList() && _list->count())
    {
        return;
    }
    _ids = value.toStringList();
    _refresh();
}

void ProcessorFavoritesEditor::_refresh()
{
    const QSignalBlocker guard(_list);
    _list->clear();
    QMap<QString, QString> labels;
    for (const auto& type : _registry.types())
    {
        labels.insert(type.id, type.title);
    }
    auto append = [this](const QString& id, const QString& title, bool checked) {
        auto* item = new QListWidgetItem(title, _list);
        item->setData(Qt::UserRole, id);
        item->setToolTip(id);
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    };
    for (const auto& id : _ids)
    {
        append(id, labels.contains(id) ? labels.take(id) : tr("%1 (unavailable)").arg(id), true);
    }
    for (auto it = labels.cbegin(); it != labels.cend(); ++it)
    {
        append(it.key(), it.value(), false);
    }
}

ProcessorFavoritesDraft::ProcessorFavoritesDraft(ProcessorFavorites& owner) : _baseline(owner.ids())
{
    _settings.setValue("favorites", _baseline);
}

Settings::Node ProcessorFavoritesDraft::node()
{
    return _settings.node("");
}

bool ProcessorFavoritesDraft::apply(ProcessorFavorites& owner, QString* error)
{
    const auto ids = _settings.value("favorites").toStringList();
    if (ids == _baseline)
    {
        return true;
    }
    if (owner.ids() != _baseline)
    {
        if (error)
        {
            *error = QObject::tr("Processor favorites changed in another editor. Reopen settings.");
        }
        return false;
    }
    if (!owner.setIds(ids, error))
    {
        return false;
    }
    _baseline = ids;
    return true;
}
