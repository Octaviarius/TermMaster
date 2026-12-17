#include "LineflowSettingsEditor.h"

#include "../../Processing/TerminalProcessing.h"
#include "../../Terminal/ProcessingRouter.h"
#include "../Terminal/TerminalProcessingPanel.h"

#include <QVBoxLayout>

LineflowSettingsEditor::LineflowSettingsEditor(ProcessorRegistry&      registry,
                                               SettingsWidgetRegistry& editors,
                                               ProcessorFavorites*     favorites,
                                               const QString&          directory,
                                               QWidget*                parent) : SettingsFieldEditor(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* router = new ProcessingRouter(this);
    _panel       = new TerminalProcessingPanel(
        registry,
        editors,
        *router,
        {},
        [this](const QVariantMap&, const QVariantMap& candidate, QString* error) {
            if (!TerminalProcessing::validateMode(candidate, error))
            {
                return false;
            }
            _value = candidate;
            emit valueChanged();
            return true;
        },
        this,
        favorites);
    _panel->setWorkspaceDirectory(directory);
    _panel->setDraftMode();
    layout->addWidget(_panel);
    layout->addWidget(_panel->propertiesWidget());
    connect(_panel, &TerminalProcessingPanel::pendingPropertiesChanged, this, &SettingsFieldEditor::validationChanged);
}

QVariant LineflowSettingsEditor::value() const
{
    return _value;
}

void LineflowSettingsEditor::setValue(const QVariant& value)
{
    if (_value == value.toMap())
    {
        return;
    }
    _value = value.toMap();
    _panel->setConfiguration(_value);
}

QString LineflowSettingsEditor::inputError() const
{
    if (_panel->hasPendingProperties())
    {
        return tr("Use or revert the edited properties first.");
    }
    QString error;
    TerminalProcessing::validateMode(_value, &error);
    return error;
}

TerminalProcessingPanel* LineflowSettingsEditor::panel() const
{
    return _panel;
}
