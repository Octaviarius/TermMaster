#include "PathEditor.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QSignalBlocker>
#include <Termaster/Core/Gui/Path/PathInput.h>
#include <algorithm>
#include <limits>

PathEditor::PathEditor(const SettingsSchema::Field& field, QWidget* parent) : SettingsFieldEditor(parent)
{
    PathInput::Options options;
    options.mode            = field.widget == "directoryPath"                       ? PathInput::Mode::Directory :
                              field.presentation.value("mode").toString() == "save" ? PathInput::Mode::SaveFile :
                                                                                      PathInput::Mode::OpenFile;
    options.title           = field.presentation.value("title").toString();
    options.filter          = field.presentation.value("filter").toString();
    options.baseDirectory   = field.presentation.value("baseDirectory").toString();
    options.placeholderText = field.presentation.value("placeholder").toString();
    QVariant suggestions    = field.presentation.value("suggestions");
    if (suggestions.metaType().id() == QMetaType::QVariantMap)
    {
#ifdef Q_OS_WIN
        suggestions = suggestions.toMap().value("windows");
#else
        suggestions = suggestions.toMap().value("unix");
#endif
    }
    options.suggestions = suggestions.toStringList();
    for (const auto& suggestion : suggestions.toList())
    {
        if (!options.suggestions.contains(suggestion.toString()))
        {
            options.suggestions.append(suggestion.toString());
        }
    }
    _input       = new PathInput(options, this);
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(_input);
    _input->lineEdit()->setAccessibleName(field.title);
    _input->lineEdit()->setMaxLength(
        std::clamp(field.definition.value("maxLength", 32767).toInt(), 0, std::numeric_limits<int>::max()));
    _input->setReadOnly(field.readOnly);
    setFocusProxy(_input->lineEdit());
    connect(_input, &PathInput::pathChanged, this, [this] {
        _untouched = false;
        emit valueChanged();
    });
}

QVariant PathEditor::value() const
{
    return _untouched ? _value : QVariant(_input->path());
}

void PathEditor::setValue(const QVariant& value)
{
    const QSignalBlocker blocker(_input);
    _value     = value;
    _untouched = true;
    _input->setPath(value.toString());
}
