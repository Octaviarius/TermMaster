#include <QCompleter>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QToolButton>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/Path/PathInput.h>
#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>

PathInput::PathInput(const Options& options, QWidget* parent) :
    QWidget(parent), _options(options), _line(new QLineEdit(this)), _browse(new QToolButton(this))
{
    if (_options.title.isEmpty())
    {
        _options.title = _options.mode == Mode::Directory ? tr("Select directory") :
                         _options.mode == Mode::SaveFile  ? tr("Select output file") :
                                                            tr("Select file");
    }
    if (_options.filter.isEmpty())
    {
        _options.filter = tr("All files (*)");
    }

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(_line, 1);
    layout->addWidget(_browse, 0, Qt::AlignVCenter);
    _line->setObjectName("pathText");
    _line->setPlaceholderText(_options.placeholderText);
    _line->installEventFilter(this);
    if (!_options.suggestions.isEmpty())
    {
        auto* completer = new QCompleter(_options.suggestions, _line);
        completer->setCompletionMode(QCompleter::PopupCompletion);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        completer->setMaxVisibleItems(12);
        _line->setCompleter(completer);
    }
    _browse->setObjectName("browsePath");
    _browse->setIcon(Icons::icon("folder-open"));
    _browse->setToolTip(_options.title);
    _browse->setAccessibleName(_options.title);
    setFocusProxy(_line);
    connect(_line, &QLineEdit::textChanged, this, &PathInput::pathChanged);
    connect(_browse, &QToolButton::clicked, this, &PathInput::_choose);
    _alignButton();
}

QLineEdit* PathInput::lineEdit() const
{
    return _line;
}

QString PathInput::path() const
{
    return _line->text();
}

void PathInput::setPath(const QString& path)
{
    _line->setText(path);
}

void PathInput::setBaseDirectory(const QString& directory)
{
    _options.baseDirectory = directory;
}

void PathInput::setReadOnly(bool readOnly)
{
    _line->setReadOnly(readOnly);
    _browse->setEnabled(!readOnly);
    if (readOnly && _dialog)
    {
        _dialog->reject();
    }
}

bool PathInput::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == _line
        && (event->type() == QEvent::Resize || event->type() == QEvent::StyleChange
            || event->type() == QEvent::FontChange || event->type() == QEvent::DevicePixelRatioChange))
    {
        _alignButton();
    }
    return QWidget::eventFilter(watched, event);
}

void PathInput::_choose()
{
    if (_line->isReadOnly())
    {
        return;
    }
    if (_dialog)
    {
        _dialog->raise();
        _dialog->activateWindow();
        return;
    }

    auto* dialog = new QFileDialog(this, _options.title);
    _dialog      = dialog;
    dialog->setObjectName("pathDialog");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setAcceptMode(_options.mode == Mode::SaveFile ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
    dialog->setFileMode(_options.mode == Mode::Directory ? QFileDialog::Directory :
                        _options.mode == Mode::SaveFile  ? QFileDialog::AnyFile :
                                                           QFileDialog::ExistingFile);
    dialog->setOption(QFileDialog::ShowDirsOnly, _options.mode == Mode::Directory);
    // A selected draft never writes or truncates a file.
    dialog->setOption(QFileDialog::DontConfirmOverwrite);
    if (_options.mode != Mode::Directory)
    {
        dialog->setNameFilter(_options.filter);
    }

    const QString base    = _options.baseDirectory.isEmpty() ? QDir::currentPath() : _options.baseDirectory;
    const QString initial = _line->text().isEmpty() ? base : QDir(base).absoluteFilePath(_line->text());
    if (_options.mode == Mode::Directory || _line->text().isEmpty())
    {
        dialog->setDirectory(initial);
    }
    else
    {
        const QFileInfo file(initial);
        dialog->setDirectory(file.absolutePath());
        dialog->selectFile(file.fileName());
    }

    connect(dialog, &QFileDialog::fileSelected, this, [this](const QString& path) {
        if (_line->isReadOnly())
        {
            return;
        }
        if (_options.updateOnSelection)
        {
            setPath(path);
        }
        emit pathSelected(path);
    });
    dialog->open();
}

void PathInput::_alignButton()
{
    const int size = SettingsFieldEditor::controlVisualHeight(_line);
    _browse->setFixedSize(size, size);
}
