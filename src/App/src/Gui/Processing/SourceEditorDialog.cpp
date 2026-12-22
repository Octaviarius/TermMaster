#include "SourceEditorDialog.h"

#include <QAction>
#include <QCloseEvent>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QSyntaxHighlighter>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QThread>
#include <QToolBar>
#include <QUuid>
#include <QVBoxLayout>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/Path/PathInput.h>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <Termaster/Core/Gui/ToolbarStyle.h>
#include <Termaster/Core/Processing/ProcessorFixture.h>
#include <atomic>
#include <stdexcept>

namespace
{
constexpr qsizetype maxSource = 2 * 1024 * 1024;
QByteArray          digest(const QByteArray& value)
{
    return QCryptographicHash::hash(value, QCryptographicHash::Sha256);
}
class CodeEditor final : public QPlainTextEdit
{
    class Gutter final : public QWidget
    {
        CodeEditor* _editor;

    public:
        explicit Gutter(CodeEditor* editor) : QWidget(editor), _editor(editor)
        {
        }
        void paintEvent(QPaintEvent*) override
        {
            _editor->paintNumbers(this);
        }
    };
    Gutter* _gutter;
    QString _lineComment;
    QString _indentAfter;
    int     _indentWidth;

public:
    explicit CodeEditor(const ProcessorCatalog::SourceTools& tools, QWidget* parent) :
        QPlainTextEdit(parent), _gutter(new Gutter(this)), _lineComment(tools.lineComment),
        _indentAfter(tools.indentAfter), _indentWidth(qBound(1, tools.indentWidth, 16))
    {
        setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        setLineWrapMode(NoWrap);
        setTabStopDistance(fontMetrics().horizontalAdvance(' ') * _indentWidth);

        connect(this, &QPlainTextEdit::blockCountChanged, this, [this] { margins(); });
        connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect&, int) { _gutter->update(); });
        auto* comment = new QShortcut(QKeySequence("Ctrl+/"), this);
        connect(comment, &QShortcut::activated, this, [this] { indent(0); });
        auto* plus = new QShortcut(QKeySequence("Ctrl++"), this);
        connect(plus, &QShortcut::activated, this, [this] {
            zoomIn();
            margins();
        });
        connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::highlightBrackets);
        auto* minus = new QShortcut(QKeySequence("Ctrl+-"), this);
        connect(minus, &QShortcut::activated, this, [this] {
            zoomOut();
            margins();
        });
        margins();
    }
    void changeEvent(QEvent* event) override
    {
        QPlainTextEdit::changeEvent(event);
        if (event->type() == QEvent::PaletteChange)
        {
            highlightBrackets();
            if (auto* highlighter = document()->findChild<QSyntaxHighlighter*>())
            {
                highlighter->rehighlight();
            }
        }
    }

    void highlightBrackets()
    {
        QList<QTextEdit::ExtraSelection> highlights;
        const QString                    source   = toPlainText();
        const QString                    pairs    = "()[]{}";
        int                              position = textCursor().position();
        if (position > 0 && pairs.contains(source[position - 1]))
        {
            --position;
        }
        if (position < source.size())
        {
            const int kind = pairs.indexOf(source[position]);
            if (kind >= 0)
            {
                const int step  = kind % 2 == 0 ? 1 : -1;
                int       depth = 1;
                for (int index = position + step;
                     index >= 0 && index < source.size() && qAbs(index - position) < 100000;
                     index += step)
                {
                    if (source[index] == source[position])
                    {
                        ++depth;
                    }
                    if (source[index] == pairs[kind + step])
                    {
                        --depth;
                    }
                    if (!depth)
                    {
                        for (const int match : {position, index})
                        {
                            QTextEdit::ExtraSelection item;
                            item.cursor = textCursor();
                            item.cursor.setPosition(match);
                            item.cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                            item.format.setBackground(palette().highlight());
                            item.format.setForeground(palette().highlightedText());
                            highlights.append(item);
                        }
                        break;
                    }
                }
            }
        }
        setExtraSelections(highlights);
    }

    void margins()
    {
        setViewportMargins(16 + fontMetrics().horizontalAdvance('9') * QString::number(blockCount()).size(), 0, 0, 0);
    }
    void paintNumbers(QWidget* gutter)
    {
        QPainter painter(gutter);
        painter.fillRect(gutter->rect(), palette().alternateBase());
        painter.setPen(palette().color(QPalette::Text));
        QTextBlock block = firstVisibleBlock();
        while (block.isValid())
        {
            const QRectF rect = blockBoundingGeometry(block).translated(contentOffset());
            if (rect.top() > height())
            {
                break;
            }
            if (block.isVisible())
            {
                painter.drawText(0,
                                 qRound(rect.top()),
                                 gutter->width() - 5,
                                 fontMetrics().height(),
                                 Qt::AlignRight,
                                 QString::number(block.blockNumber() + 1));
            }
            block = block.next();
        }
    }
    void indent(int direction)
    {
        QTextCursor cursor = textCursor();
        const int   end    = cursor.selectionEnd();
        cursor.setPosition(cursor.selectionStart());
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.beginEditBlock();
        int remaining = document()->findBlock(end).blockNumber() - cursor.blockNumber() + 1;
        while (remaining-- > 0)
        {
            if (direction > 0)
            {
                cursor.insertText(QString(_indentWidth, ' '));
            }
            else if (direction < 0)
            {
                for (int i = 0; i < _indentWidth && document()->characterAt(cursor.position()) == ' '; ++i)
                {
                    cursor.deleteChar();
                }
            }
            else if (!_lineComment.isEmpty() && cursor.block().text().startsWith(_lineComment))
            {
                for (int i = 0; i < _lineComment.size(); ++i)
                {
                    cursor.deleteChar();
                }
                if (document()->characterAt(cursor.position()) == ' ')
                {
                    cursor.deleteChar();
                }
            }
            else
            {
                if (!_lineComment.isEmpty())
                {
                    cursor.insertText(_lineComment + " ");
                }
            }
            cursor.movePosition(QTextCursor::NextBlock);
        }
        cursor.endEditBlock();
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPlainTextEdit::paintEvent(event);
        QPainter painter(viewport());
        QColor   color = palette().color(QPalette::Text);
        color.setAlpha(35);
        painter.setPen(color);
        QTextBlock block   = firstVisibleBlock();
        const int  advance = fontMetrics().horizontalAdvance(' ');
        while (block.isValid())
        {
            const QRectF rectangle = blockBoundingGeometry(block).translated(contentOffset());
            if (rectangle.top() > viewport()->height())
            {
                break;
            }
            const QString text   = block.text();
            int           spaces = 0;
            while (spaces < text.size() && text[spaces] == ' ')
            {
                ++spaces;
            }
            for (int column = _indentWidth; column <= spaces; column += _indentWidth)
            {
                const int x = qRound(contentOffset().x()) + column * advance;
                painter.drawLine(x, qRound(rectangle.top()), x, qRound(rectangle.bottom()));
            }
            block = block.next();
        }
    }
    void resizeEvent(QResizeEvent* event) override
    {
        QPlainTextEdit::resizeEvent(event);
        _gutter->setGeometry(0, 0, viewportMargins().left(), height());
    }
    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)
        {
            indent(event->key() == Qt::Key_Tab ? 1 : -1);
            return;
        }
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        {
            const QString before = textCursor().block().text().left(textCursor().positionInBlock());
            QString       spaces = QRegularExpression("^\\s*").match(before).captured();
            if (!_indentAfter.isEmpty() && before.trimmed().endsWith(_indentAfter))
            {
                spaces += QString(_indentWidth, ' ');
            }
            QPlainTextEdit::keyPressEvent(event);
            insertPlainText(spaces);
            return;
        }
        QPlainTextEdit::keyPressEvent(event);
    }
};
} // namespace

struct SourceEditorDialog::Data
{
    std::shared_ptr<const ProcessorCatalog::SourceTools> tools;
    ProcessorRegistry&                                   registry;
    QSyntaxHighlighter*                                  highlighter    = nullptr;
    int                                                  inlineChannels = 0;
    QFormLayout*                                         fields         = nullptr;
    QToolBar*                                            toolbar        = nullptr;
    QAction*                                             save           = nullptr;
    QAction*                                             check          = nullptr;
    QAction*                                             test           = nullptr;
    QAction*                                             applySource    = nullptr;
    QAction*                                             stop           = nullptr;
    QAction*                                             help           = nullptr;
    QAction*                                             separator      = nullptr;
    QAction*                                             restart        = nullptr;
    QVariantMap                                          baseline;
    QVariantMap                                          cleanMetadata;
    QVariantMap                                          cleanParameters;
    bool                                                 parametersInitialized = false;
    QVariantMap                                          testDefinitions;
    QList<QPointer<QThread>>                             jobs;
    QSpinBox*                                            startupTimeout = nullptr;
    QSpinBox*                                            packetTimeout  = nullptr;
    QSpinBox*                                            stopTimeout    = nullptr;
    QVariantMap                                          description;
    QVariantMap                                          originalSource;
    SettingsWidgetRegistry&                              widgets;
    Apply                                                apply;
    QString                                              id;
    QString                                              directory;
    QString                                              workspaceDirectory;
    QString                                              loadedPath;
    QByteArray                                           loadedDigest;
    QByteArray                                           checkedDigest;
    CodeEditor*                                          editor        = nullptr;
    QLineEdit*                                           name          = nullptr;
    PathInput*                                           fileInput     = nullptr;
    PathInput*                                           runtimeInput  = nullptr;
    QLineEdit*                                           file          = nullptr;
    QLineEdit*                                           runtime       = nullptr;
    QComboBox*                                           executionMode = nullptr;
    QLineEdit*                                           className     = nullptr;
    QComboBox*                                           port          = nullptr;
    QComboBox*                                           format        = nullptr;
    QComboBox*                                           encoding      = nullptr;
    QPlainTextEdit*                                      input         = nullptr;
    QPlainTextEdit*                                      output        = nullptr;
    QTextBrowser*                                        diagnostics   = nullptr;
    QProcess*                                            environment   = nullptr;
    QLabel*                                              status        = nullptr;
    QPlainTextEdit*                                      ports         = nullptr;
    QVBoxLayout*                                         properties    = nullptr;
    SettingsFormWidget*                                  formWidget    = nullptr;
    SettingsFormModel*                                   form          = nullptr;
    std::unique_ptr<Settings>                            settings;
    std::shared_ptr<const SettingsSchema>                schema;
    std::shared_ptr<std::atomic_bool>                    cancelled;
    bool                                                 busy     = false;
    bool                                                 released = false;
    void                                                 setBusy(bool running)
    {
        busy = running;
        if (inlineChannels)
        {
            save->setEnabled(!running);
            check->setEnabled(!running);
            test->setVisible(!running);
            stop->setVisible(running);
        }
    }

    QVariantMap source() const
    {
        QVariantMap result = originalSource;
        result.remove("description");
        result.remove("digest");
        result.insert("code", editor->toPlainText());
        QString storedFile = file->text();
        if (!workspaceDirectory.isEmpty() && QDir::isAbsolutePath(storedFile))
        {
            const QString relative = QDir(workspaceDirectory).relativeFilePath(storedFile);
            if (relative != ".." && !relative.startsWith("../") && !QDir::isAbsolutePath(relative))
            {
                storedFile = relative;
            }
        }
        if (inlineChannels)
        {
            result.remove("file");
        }
        else
        {
            result.insert("file", storedFile);
        }
        result.insert("startupTimeoutMs", startupTimeout->value());
        result.insert("timeoutMs", packetTimeout->value());
        result.insert("stopTimeoutMs", stopTimeout->value());
        result.insert(tools->runtimeKey, runtime->text());
        result.insert("className", className->text());
        if (executionMode)
        {
            result.insert("executionMode", executionMode->currentData());
        }
        result.insert("directory", workspaceDirectory.isEmpty() ? directory : workspaceDirectory);
        return result;
    }
    QVariantMap metadata() const
    {
        auto values = source();
        values.remove("code");
        values.remove("directory");
        values.insert("displayName", name->text());
        return values;
    }
    QVariantMap parameters() const
    {
        if (!form)
        {
            return {};
        }
        auto values = settings ? settings->node("configuration").values() : QVariantMap {};
        for (const auto& field : form->schema().fields())
        {
            values.remove(field.key);
        }
        const auto activeDraft = form->values();
        for (auto it = activeDraft.begin(); it != activeDraft.end(); ++it)
        {
            values.insert(it.key(), it.value());
        }
        for (const auto& field : form->schema().fields())
        {
            if (form->contains(field.key))
            {
                values.insert(field.key, form->value(field.key));
            }
        }
        return values;
    }
    bool isDirty() const
    {
        return editor->document()->isModified() || metadata() != cleanMetadata
            || (form && (!form->isValid() || (parametersInitialized && parameters() != cleanParameters)));
    }
    QString resolvedPath() const
    {
        return QDir::isAbsolutePath(file->text()) ?
                   file->text() :
                   QDir(workspaceDirectory.isEmpty() ? directory : workspaceDirectory).absoluteFilePath(file->text());
    }
    QByteArray revision() const
    {
        return digest(SettingsSchema::serializeValue(source()));
    }
    void message(const QString& text)
    {
        QString                  html = text.left(65536).toHtmlEscaped();
        const QRegularExpression lines("line ([0-9]+)");
        html.replace(lines, "<a href=\"line:\\1\">line \\1</a>");
        diagnostics->setHtml("<pre>" + html + "</pre>");
    }
    Data(std::shared_ptr<const ProcessorCatalog::SourceTools> sourceTools,
         ProcessorRegistry&                                   processors,
         SettingsWidgetRegistry&                              registry,
         Apply                                                callback) :
        tools(std::move(sourceTools)), registry(processors), widgets(registry), apply(std::move(callback))
    {
    }
};

SourceEditorDialog::SourceEditorDialog(QVariantMap                                          definition,
                                       std::shared_ptr<const ProcessorCatalog::SourceTools> tools,
                                       ProcessorRegistry&                                   registry,
                                       SettingsWidgetRegistry&                              widgets,
                                       Apply                                                apply,
                                       QWidget*                                             parent) :
    QDialog(parent), _data(std::make_unique<Data>(std::move(tools), registry, widgets, std::move(apply)))
{
    auto& d = *_data;
    if (!d.tools || !d.tools->inspect || !d.tools->definition)
    {
        throw std::invalid_argument("Source editor requires registered source tools");
    }
    d.baseline = definition;
    d.id       = definition.value("id").toString();
    if (d.id.isEmpty())
    {
        d.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    d.originalSource = definition.value("source").toMap();
    setWindowTitle(d.tools->title);
    resize(1180, 800);
    auto* layout  = new QVBoxLayout(this);
    auto* toolbar = new QToolBar(this);
    ToolbarStyle::install(toolbar);
    d.toolbar = toolbar;
    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    layout->setSpacing(6);
    layout->setContentsMargins(10, 10, 10, 10);
    auto* heading = new QHBoxLayout;
    layout->addLayout(heading);
    toolbar->setIconSize(QSize(20, 20));
    heading->addWidget(toolbar);
    heading->addSpacing(12);
    heading->addWidget(new QLabel(tr("Name:"), this));
    d.name                    = new QLineEdit(definition.value("name", d.tools->title).toString(), this);
    const auto characterWidth = d.name->fontMetrics().horizontalAdvance(QLatin1Char('M'));
    d.name->setMinimumWidth(characterWidth * 20);
    d.name->setMaximumWidth(characterWidth * 32);
    d.name->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    heading->addWidget(d.name);
    heading->addStretch();
    const auto action = [this, toolbar](const QString&        title,
                                        const QString&        icon,
                                        const QKeySequence&   shortcut,
                                        std::function<void()> callback) {
        auto* item = toolbar->addAction(Icons::icon(icon), title);
        item->setToolTip(title);
        item->setShortcut(shortcut);
        item->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        connect(item, &QAction::triggered, this, std::move(callback));
        return item;
    };
    d.save        = action(tr("Save"), "save", QKeySequence::Save, [this] {
        if (_data->inlineChannels)
        {
            _check(true);
        }
        else
        {
            _save();
        }
    });
    d.check       = action(tr("Check"), "Check", QKeySequence("Ctrl+Return"), [this] { _check(); });
    d.test        = action(tr("Test"), "play", QKeySequence("Ctrl+T"), [this] { _test(); });
    d.applySource = action(tr("Apply"), "arrow-right", QKeySequence("Ctrl+Shift+Return"), [this] { _check(true); });
    d.applySource->setToolTip(tr("Validate and publish this workspace processor"));
    d.separator           = toolbar->addSeparator();
    d.restart             = action(tr("Restart"), "rotate-cw", {}, [this] { emit restartRequested(_data->id); });
    d.stop                = action(tr("Stop"), "square", {}, [this] {
        if (_data->cancelled)
        {
            _data->cancelled->store(true);
        }
        if (!_data->inlineChannels)
        {
            emit stopRequested(_data->id);
        }
    });
    d.help                = action(tr("Help"), "Help", QKeySequence::HelpContents, [this] { emit helpRequested(); });
    auto* executionHost   = new QWidget(this);
    auto* executionLayout = new QVBoxLayout(executionHost);
    executionLayout->setContentsMargins(8, 8, 8, 8);
    auto* fields = new QFormLayout;
    executionLayout->addLayout(fields);
    d.fields = fields;
    fields->setLabelAlignment(Qt::AlignRight);
    PathInput::Options sourceOptions;
    sourceOptions.title             = tr("Open source");
    sourceOptions.filter            = d.tools->fileFilter;
    sourceOptions.updateOnSelection = false;
    d.fileInput                     = new PathInput(sourceOptions, executionHost);
    d.file                          = d.fileInput->lineEdit();
    d.file->setText(d.originalSource.value("file").toString());

    PathInput::Options runtimeOptions;
    runtimeOptions.title = tr("Select runtime executable");
    d.runtimeInput       = new PathInput(runtimeOptions, executionHost);
    d.runtime            = d.runtimeInput->lineEdit();
    d.runtime->setText(
        d.originalSource.value(d.tools->runtimeKey, d.tools->defaultRuntime ? d.tools->defaultRuntime() : QString {})
            .toString());
    d.className = new QLineEdit(d.originalSource.value("className", d.tools->defaultClass).toString(), this);
    fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    fields->setRowWrapPolicy(QFormLayout::WrapLongRows);
    if (!d.tools->executionModes.isEmpty())
    {
        d.executionMode = new QComboBox(executionHost);
        d.executionMode->setObjectName("sourceExecutionMode");
        for (const auto& mode : d.tools->executionModes)
        {
            d.executionMode->addItem(mode.title, mode.id);
        }
        const auto selected = d.originalSource.value("executionMode", d.tools->defaultExecutionMode).toString();
        const int  index    = d.executionMode->findData(selected);
        if (index < 0 && !selected.isEmpty())
        {
            d.executionMode->addItem(tr("Unavailable: %1").arg(selected), selected);
        }
        d.executionMode->setCurrentIndex(qMax(0, d.executionMode->findData(selected)));
        fields->addRow(tr("Execution:"), d.executionMode);
        auto* description = new QLabel(executionHost);
        description->setObjectName("sourceExecutionDescription");
        description->setWordWrap(true);
        fields->addRow(description);
        const auto updateDescription = [this, description] {
            QString text;
            for (const auto& mode : _data->tools->executionModes)
            {
                if (mode.id == _data->executionMode->currentData().toString())
                {
                    text = mode.description;
                    break;
                }
            }
            description->setText(text);
            description->setVisible(!text.isEmpty());
        };
        connect(d.executionMode, &QComboBox::currentIndexChanged, this, updateDescription);
        updateDescription();
    }
    fields->addRow(tr("Source file:"), d.fileInput);
    connect(d.fileInput, &PathInput::pathSelected, this, [this](const QString& path) {
        auto& state = *_data;
        if (state.editor->document()->isModified()
            && QMessageBox::question(this, tr("Open source"), tr("Discard the current source draft?"))
                   != QMessageBox::Yes)
        {
            return;
        }

        QFile file(path);
        if (!file.open(QIODevice::ReadOnly) || file.size() > maxSource)
        {
            state.message(tr("Source cannot be read or exceeds 2 MiB."));
            return;
        }

        const QByteArray bytes = file.readAll();
        state.file->setText(path);
        state.loadedPath   = path;
        state.loadedDigest = digest(bytes);
        state.editor->setPlainText(QString::fromUtf8(bytes));
        state.editor->document()->setModified(false);
    });
    fields->addRow(d.tools->runtimeTitle + ":", d.runtimeInput);
    fields->addRow(tr("Processor class:"), d.className);
    const auto timeoutControl = [this, &d](const QString& key, int fallback) {
        auto* control = new QSpinBox(this);
        control->setRange(20, 30000);
        control->setSuffix(tr(" ms"));
        control->setObjectName(key);
        control->setValue(d.originalSource.value(key, fallback).toInt());
        return control;
    };
    d.startupTimeout = timeoutControl("startupTimeoutMs", 3500);
    d.packetTimeout  = timeoutControl("timeoutMs", 1000);
    d.stopTimeout    = timeoutControl("stopTimeoutMs", 250);
    fields->addRow(tr("Startup:"), d.startupTimeout);
    fields->addRow(tr("Packet:"), d.packetTimeout);
    fields->addRow(tr("Stop grace:"), d.stopTimeout);
    if (d.executionMode)
    {
        const auto updateDeadlines = [this] {
            bool supported = true;
            for (const auto& mode : _data->tools->executionModes)
            {
                if (mode.id == _data->executionMode->currentData().toString())
                {
                    supported = mode.supportsDeadlines;
                }
            }
            for (auto* control : {_data->startupTimeout, _data->packetTimeout, _data->stopTimeout})
            {
                control->setEnabled(supported);
                control->setToolTip(
                    supported ? QString {} :
                                tr("This execution mode uses cooperative cancellation and cannot enforce deadlines."));
            }
        };
        connect(d.executionMode, &QComboBox::currentIndexChanged, this, updateDeadlines);
        updateDeadlines();
    }
    auto* environmentActions = new QVBoxLayout;
    for (int index = 0; index < d.tools->environmentActions.size(); ++index)
    {
        auto* button = new QPushButton(d.tools->environmentActions[index].title, this);
        environmentActions->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, index] { _environment(index); });
    }
    executionLayout->addLayout(environmentActions);
    executionLayout->addStretch();
    auto* findHost = new QWidget(this);
    findHost->setObjectName("sourceFindBar");
    auto* find = new QHBoxLayout(findHost);
    find->setContentsMargins(0, 0, 0, 0);
    auto* search = new QLineEdit(this);
    search->setPlaceholderText(tr("Find (literal, case sensitive)"));
    auto* replacement = new QLineEdit(this);
    replacement->setPlaceholderText(tr("Replace with"));
    find->addWidget(search);
    find->addWidget(replacement);
    auto* next       = new QPushButton(tr("Find next"), this);
    auto* replace    = new QPushButton(tr("Replace"), this);
    auto* replaceAll = new QPushButton(tr("Replace all"), this);
    find->addWidget(next);
    find->addWidget(replace);
    find->addWidget(replaceAll);
    auto* hideFind = new QPushButton(tr("Close"), findHost);
    find->addWidget(hideFind);
    connect(hideFind, &QPushButton::clicked, findHost, &QWidget::hide);
    layout->addWidget(findHost);
    findHost->hide();
    auto* vertical   = new QSplitter(Qt::Vertical, this);
    auto* horizontal = new QSplitter(Qt::Horizontal, vertical);
    d.editor         = new CodeEditor(*d.tools, horizontal);
    if (d.tools->highlighter)
    {
        d.highlighter = d.tools->highlighter(d.editor->document());
    }
    d.editor->setPlainText(
        d.originalSource.value("code", d.tools->templateSource ? d.tools->templateSource(2) : QString {}).toString());
    d.editor->document()->setModified(false);
    auto* preview = new QTabWidget(horizontal);
    preview->setObjectName("sourceInspector");
    preview->setMinimumWidth(260);
    auto* propertyHost = new QWidget(preview);
    d.properties       = new QVBoxLayout(propertyHost);
    d.properties->setAlignment(Qt::AlignTop);
    d.properties->addWidget(new QLabel(tr("Check the source to preview declared properties."), propertyHost));
    preview->addTab(propertyHost, tr("Properties"));
    d.ports = new QPlainTextEdit(preview);
    d.ports->setReadOnly(true);
    preview->addTab(d.ports, tr("Ports"));
    auto* executionScroll = new QScrollArea(preview);
    executionScroll->setWidgetResizable(true);
    executionScroll->setFrameShape(QFrame::NoFrame);
    executionScroll->setWidget(executionHost);
    preview->addTab(executionScroll, tr("Execution"));
    horizontal->setStretchFactor(0, 3);
    horizontal->setStretchFactor(1, 1);
    horizontal->setSizes({840, 310});
    vertical->setCollapsible(0, false);
    auto* testHost = new QWidget(vertical);
    auto* tests    = new QVBoxLayout(testHost);
    tests->setContentsMargins(0, 0, 0, 0);
    tests->setSpacing(4);
    auto* testOptions = new QHBoxLayout;
    d.port            = new QComboBox(testHost);
    d.port->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    d.port->addItem(tr("Rx input"), 0);
    d.port->addItem(tr("Tx input"), 1);
    d.format = new QComboBox(testHost);
    d.format->addItems({tr("HEX"), tr("Text")});
    d.encoding = new QComboBox(testHost);
    d.encoding->addItems({"UTF-8", "Latin-1"});
    testOptions->addWidget(new QLabel(tr("Test packet:"), testHost));
    testOptions->addWidget(d.port, 1);
    testOptions->addWidget(d.format);
    testOptions->addWidget(d.encoding);
    testOptions->addStretch();
    auto* testTabs = new QTabWidget(testHost);
    d.input        = new QPlainTextEdit(testTabs);
    d.input->setPlaceholderText(tr("Whole packet fixture. Empty input is an empty packet. HEX accepts 00 bytes."));
    d.output = new QPlainTextEdit(testTabs);
    d.output->setReadOnly(true);
    d.diagnostics = new QTextBrowser(testTabs);
    d.diagnostics->setOpenLinks(false);
    connect(d.diagnostics, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        if (url.scheme() != "line")
        {
            return;
        }
        const QTextBlock block = _data->editor->document()->findBlockByNumber(url.path().toInt() - 1);
        if (!block.isValid())
        {
            return;
        }
        auto cursor = _data->editor->textCursor();
        cursor.setPosition(block.position());
        _data->editor->setTextCursor(cursor);
        _data->editor->centerCursor();
        _data->editor->setFocus();
    });
    testTabs->addTab(d.input, tr("Input"));
    testTabs->addTab(d.output, tr("Output"));
    testTabs->addTab(d.diagnostics, tr("Diagnostics"));
    testTabs->setCornerWidget(new QWidget(testTabs));
    auto* fixtureControls = testTabs->cornerWidget();
    fixtureControls->setLayout(testOptions);
    testOptions->setContentsMargins(6, 0, 0, 0);
    tests->addWidget(testTabs);
    layout->addWidget(vertical, 1);
    vertical->setStretchFactor(0, 4);
    vertical->setStretchFactor(1, 1);
    vertical->setSizes({560, 150});
    d.status     = new QLabel(tr("Draft — source has not been checked or executed."), this);
    auto* footer = new QHBoxLayout;
    footer->addWidget(d.status, 1);
    d.status->setWordWrap(true);
    layout->addLayout(footer);
    auto* close = new QPushButton(tr("Close"), this);
    footer->addWidget(close);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(d.editor->document(), &QTextDocument::modificationChanged, this, [this](bool dirty) {
        setWindowTitle(_data->tools->title + (dirty ? " *" : ""));
    });
    connect(next, &QPushButton::clicked, this, [this, search] {
        if (!_data->editor->find(search->text()))
        {
            auto cursor = _data->editor->textCursor();
            cursor.movePosition(QTextCursor::Start);
            _data->editor->setTextCursor(cursor);
            _data->editor->find(search->text());
        }
    });
    connect(replace, &QPushButton::clicked, this, [this, search, replacement] {
        auto cursor = _data->editor->textCursor();
        if (cursor.selectedText() == search->text())
        {
            cursor.insertText(replacement->text());
        }
    });
    connect(replaceAll, &QPushButton::clicked, this, [this, search, replacement] {
        if (search->text().isEmpty())
        {
            return;
        }
        auto cursor = _data->editor->textCursor();
        cursor.beginEditBlock();
        cursor.movePosition(QTextCursor::Start);
        _data->editor->setTextCursor(cursor);
        while (_data->editor->find(search->text()))
        {
            auto match = _data->editor->textCursor();
            match.insertText(replacement->text());
            _data->editor->setTextCursor(match);
        }
        cursor.endEditBlock();
    });
    auto* findShortcut = new QShortcut(QKeySequence::Find, this);
    findShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findShortcut, &QShortcut::activated, this, [search, findHost] {
        findHost->show();
        search->setFocus();
        search->selectAll();
    });
    auto* replaceShortcut = new QShortcut(QKeySequence::Replace, this);
    replaceShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(replaceShortcut, &QShortcut::activated, this, [findHost, replacement] {
        findHost->show();
        replacement->setFocus();
        replacement->selectAll();
    });
    d.editor->setObjectName("sourceSource");
    d.name->setObjectName("sourceName");
    d.file->setObjectName("sourceFile");
    d.runtime->setObjectName("sourceRuntime");
    d.className->setObjectName("sourceClass");
    d.status->setObjectName("sourceStatus");
    d.diagnostics->setObjectName("sourceDiagnostics");
    d.input->setObjectName("sourceInput");
    d.output->setObjectName("sourceOutput");
    d.ports->setObjectName("sourcePorts");
    if (!d.file->text().isEmpty() && QDir::isAbsolutePath(d.file->text()))
    {
        QFile source(d.file->text());
        if (source.open(QIODevice::ReadOnly) && source.size() <= maxSource)
        {
            const QByteArray bytes = source.readAll();
            d.loadedPath           = QFileInfo(source).absoluteFilePath();
            d.loadedDigest         = digest(bytes);
            const bool changed     = d.originalSource.value("code").toString().toUtf8() != bytes;
            d.editor->setPlainText(QString::fromUtf8(bytes));
            if (changed)
            {
                d.status->setText(tr("Disk source differs from the approved revision; Check before applying."));
            }
        }
        else if (QDir::isAbsolutePath(d.file->text()))
        {
            d.status->setText(tr("Source file unavailable; cached approved source retained."));
            d.message(tr("Source file is unavailable: %1").arg(source.errorString()));
        }
    }
    d.cleanMetadata = d.metadata();
}
SourceEditorDialog::~SourceEditorDialog()
{
    if (_data->cancelled)
    {
        _data->cancelled->store(true);
    }
    if (_data->environment)
    {
        _data->environment->kill();
    }
    releaseEditors();
}
QString SourceEditorDialog::helpTopic() const
{
    return _data->tools->helpTopic;
}
void SourceEditorDialog::setInlineMode(int channels)
{
    if (channels != 1 && channels != 2)
    {
        qWarning("Inline source processor requires one or two channels");
        return;
    }
    auto&      d     = *_data;
    const bool clean = !d.isDirty();
    d.inlineChannels = channels;
    if (d.originalSource.contains("file") && d.originalSource.contains("code") && !d.editor->document()->isModified())
    {
        d.editor->setPlainText(d.originalSource.value("code").toString());
    }
    d.fields->setRowVisible(d.file->parentWidget(), false);
    d.name->setReadOnly(true);
    d.name->setFrame(false);
    d.restart->setVisible(false);
    d.separator->setVisible(false);
    d.save->setToolTip(tr("Check and save to the diagram draft (Ctrl+S)"));
    d.toolbar->removeAction(d.applySource);
    d.toolbar->removeAction(d.help);
    // Keep shortcuts active while the source editor has focus.
    for (auto* item : {d.save, d.check, d.test, d.applySource, d.help})
    {
        addAction(item);
    }
    d.setBusy(d.busy);
    d.checkedDigest.clear();
    d.status->setText(tr("Inline %1 — changes apply to the diagram draft.").arg(d.tools->inlineTitle));
    if (clean)
    {
        d.cleanMetadata = d.metadata();
    }
}
void SourceEditorDialog::setDefinitions(QVariantMap definitions)
{
    _data->testDefinitions = std::move(definitions);
}
void SourceEditorDialog::setDefaultDirectory(QString directory)
{
    const bool wasClean = !_data->isDirty();
    _data->directory    = std::move(directory);
    const auto base     = _data->workspaceDirectory.isEmpty() ? _data->directory : _data->workspaceDirectory;
    _data->fileInput->setBaseDirectory(base);
    _data->runtimeInput->setBaseDirectory(base);
    if (!_data->inlineChannels && _data->file->text().isEmpty())
    {
        _data->file->setText(QDir(_data->directory).filePath(_data->id + "/" + _data->tools->defaultFile));
    }
    if (wasClean)
    {
        _data->cleanMetadata = _data->metadata();
    }
}
void SourceEditorDialog::setWorkspaceDirectory(QString directory)
{
    const bool wasClean       = !_data->isDirty();
    _data->workspaceDirectory = std::move(directory);
    const auto base           = _data->workspaceDirectory.isEmpty() ? _data->directory : _data->workspaceDirectory;
    _data->fileInput->setBaseDirectory(base);
    _data->runtimeInput->setBaseDirectory(base);
    if (!_data->inlineChannels && !_data->file->text().isEmpty() && QDir::isRelativePath(_data->file->text())
        && !_data->editor->document()->isModified())
    {
        QFile source(QDir(_data->workspaceDirectory).filePath(_data->file->text()));
        if (source.open(QIODevice::ReadOnly) && source.size() <= maxSource)
        {
            const QByteArray bytes = source.readAll();
            _data->editor->setPlainText(QString::fromUtf8(bytes));
            _data->loadedPath   = QFileInfo(source).absoluteFilePath();
            _data->loadedDigest = digest(bytes);
            if (_data->originalSource.value("code").toString().toUtf8() != bytes)
            {
                _data->status->setText(tr("Disk source differs from the approved revision; Check before applying."));
            }
        }
        else
        {
            _data->message(tr("Source file is unavailable: %1").arg(source.errorString()));
        }
    }
    if (wasClean)
    {
        _data->cleanMetadata = _data->metadata();
    }
}
QVariantMap SourceEditorDialog::definition() const
{
    return _data->baseline;
}
void SourceEditorDialog::releaseEditors()
{
    _data->released = true;
    if (_data->cancelled)
    {
        _data->cancelled->store(true);
    }
    QElapsedTimer shutdown;
    shutdown.start();
    for (const auto& job : _data->jobs)
    {
        if (job && !job->wait(qMax(0, 2000 - int(shutdown.elapsed()))))
        {
            qCritical(
                "Source worker exceeded the 2-second shutdown grace; retaining runtime ownership until it quiesces");
            // Destruction/plugin unload cannot abandon a running Core invocation.
            // Ordinary window close is bounded and vetoes closure instead.
            job->wait();
        }
    }
    _data->jobs.clear();
    delete _data->highlighter;
    _data->highlighter = nullptr;
    delete _data->formWidget;
    _data->formWidget = nullptr;
    delete _data->form;
    _data->form = nullptr;
    _data->schema.reset();
    _data->settings.reset();
    _data->released = true;
}
void SourceEditorDialog::reject()
{
    close();
}
void SourceEditorDialog::closeEvent(QCloseEvent* event)
{
    if (_data->isDirty()
        && QMessageBox::question(this,
                                 tr("Close source editor"),
                                 tr("Discard unapplied source processor changes?"),
                                 QMessageBox::Yes | QMessageBox::No,
                                 QMessageBox::No)
               != QMessageBox::Yes)
    {
        event->ignore();
        return;
    }
    if (_data->cancelled)
    {
        _data->cancelled->store(true);
    }
    QElapsedTimer shutdown;
    shutdown.start();
    for (const auto& job : _data->jobs)
    {
        if (job && !job->wait(qMax(0, 2000 - int(shutdown.elapsed()))))
        {
            _data->message(tr("Source editor shutdown is still pending. Close again after cancellation finishes."));
            event->ignore();
            return;
        }
    }
    if (_data->environment)
    {
        _data->environment->kill();
        if (!_data->environment->waitForFinished(2000))
        {
            _data->message(tr("Environment action is still stopping. Close again after it exits."));
            event->ignore();
            return;
        }
    }
    event->accept();
    QDialog::done(QDialog::Rejected);
}
void SourceEditorDialog::_check(bool applyAfter)
{
    auto& d = *_data;
    if (d.busy || d.released)
    {
        return;
    }
    if (d.editor->toPlainText().toUtf8().size() > maxSource)
    {
        d.message(tr("Source exceeds 2 MiB."));
        return;
    }
    d.setBusy(true);
    d.cancelled = std::make_shared<std::atomic_bool>(false);
    d.status->setText(tr("Checking source…"));
    const QVariantMap source    = d.source();
    const QByteArray  revision  = d.revision();
    auto              result    = std::make_shared<QVariantMap>();
    auto              error     = std::make_shared<QString>();
    const auto        cancelled = d.cancelled;
    auto*             thread    = QThread::create([tools = d.tools, source, result, error, cancelled] {
        try
        {
            *result = tools->inspect(source, error.get(), cancelled);
        }
        catch (const std::exception& failure)
        {
            *error = QString::fromUtf8(failure.what());
        }
        catch (...)
        {
            *error = QStringLiteral("Source provider inspection failed with an unknown exception");
        }
    });
    d.jobs.append(thread);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, result, error, revision, applyAfter, cancelled] {
        auto& state = *_data;
        state.setBusy(false);
        if (state.released)
        {
            return;
        }
        if (cancelled->load())
        {
            state.status->setText(tr("Source operation cancelled."));
            return;
        }
        if (!error->isEmpty())
        {
            state.message(*error);
            state.status->setText(tr("Check failed; draft retained."));
            return;
        }
        if (revision != state.revision())
        {
            state.status->setText(tr("Source changed during Check; check the current draft again."));
            return;
        }
        try
        {
            _preview(*result);
        }
        catch (const std::exception& failure)
        {
            state.message(QString::fromUtf8(failure.what()));
            return;
        }
        state.description   = *result;
        state.checkedDigest = revision;
        state.message(tr("Source descriptor check succeeded."));
        state.status->setText(
            (state.inlineChannels ? tr("Checked inline draft %1") : tr("Checked draft revision %1 — not published"))
                .arg(QString::fromLatin1(revision.toHex().left(12))));
        if (applyAfter)
        {
            _apply();
        }
    });
    thread->start();
}
void SourceEditorDialog::_preview(const QVariantMap& description)
{
    auto&       d        = *_data;
    const bool  hadForm  = d.form != nullptr;
    QVariantMap previous = hadForm ? d.parameters() : d.baseline.value("defaults").toMap();
    if (hadForm)
    {
        for (const auto& field : d.form->schema().fields())
        {
            if (d.form->contains(field.key))
            {
                previous.insert(field.key, d.form->value(field.key));
            }
        }
    }
    const QVariantMap envelope {
        {    "version",                             1},
        {       "type",   "termaster.settings-schema"},
        {"description", "Source processor properties"},
        {    "content",   description.value("schema")}
    };
    auto schema = std::make_shared<SettingsSchema>(SettingsSchema::serializeValue(envelope));
    delete d.formWidget;
    d.formWidget = nullptr;
    delete d.form;
    d.form = nullptr;
    while (auto* item = d.properties->takeAt(0))
    {
        delete item->widget();
        delete item;
    }
    d.settings         = std::make_unique<Settings>(QString {});
    QVariantMap values = description.value("defaults").toMap();
    for (auto it = previous.begin(); it != previous.end(); ++it)
    {
        values.insert(it.key(), it.value());
    }
    d.settings->setValue("configuration", values);
    d.schema = std::move(schema);
    d.form   = new SettingsFormModel(d.schema, d.settings->node("configuration"), this);
    if (d.schema->fields().isEmpty())
    {
        d.properties->addWidget(new QLabel(tr("No properties declared."), this));
    }
    else
    {
        d.formWidget = new SettingsFormWidget(*d.form, d.widgets, this);
        d.properties->addWidget(d.formWidget);
    }
    if (!d.parametersInitialized)
    {
        d.cleanParameters       = d.parameters();
        d.parametersInitialized = true;
    }
    d.ports->clear();
    d.port->clear();
    int index = 0;
    for (const auto& direction : {QString("inputs"), QString("outputs")})
    {
        for (const auto& entry : description.value(direction).toList())
        {
            const auto    port  = entry.toMap();
            const QString label = QString("%1 · %2 · %3 (%4)")
                                      .arg(port.value("title").toString(),
                                           port.value("id").toString(),
                                           port.value("flow").toString(),
                                           port.value("type").toString());
            d.ports->appendPlainText(direction + ": " + label);
            if (direction == "inputs")
            {
                d.port->addItem(label, index++);
            }
        }
    }
}
bool SourceEditorDialog::_save()
{
    auto& d = *_data;
    if (d.file->text().isEmpty())
    {
        const QString file = QFileDialog::getSaveFileName(this, tr("Save source"), d.directory, d.tools->fileFilter);
        if (file.isEmpty())
        {
            return false;
        }
        d.file->setText(file);
    }
    const QString    path  = d.resolvedPath();
    const QByteArray bytes = d.editor->toPlainText().toUtf8();
    if (bytes.size() > maxSource)
    {
        d.message(tr("Source exceeds 2 MiB."));
        return false;
    }
    QFile existing(path);
    if (!existing.exists() && path == d.loadedPath && !d.loadedDigest.isEmpty())
    {
        d.message(tr("Source file was removed externally. Select a new path to save the draft."));
        return false;
    }
    if (existing.exists())
    {
        if (!existing.open(QIODevice::ReadOnly) || existing.size() > maxSource)
        {
            d.message(tr("Cannot verify existing source file."));
            return false;
        }
        const QByteArray current = digest(existing.readAll());
        if ((path != d.loadedPath || current != d.loadedDigest) && current != digest(bytes))
        {
            d.message(tr(
                "Source file changed externally or was not loaded by this editor. Open it before replacing it, or select a new path."));
            return false;
        }
    }
    // Windows cannot atomically replace a file while this verification handle is open.
    existing.close();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
    {
        d.message(tr("Cannot create source directory."));
        return false;
    }
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size() || !output.commit())
    {
        d.message(tr("Source save failed: %1").arg(output.errorString()));
        return false;
    }
    d.loadedPath   = path;
    d.loadedDigest = digest(bytes);
    d.editor->document()->setModified(false);
    d.status->setText(tr("Source saved. Apply publishes a checked revision."));
    return true;
}
void SourceEditorDialog::_apply()
{
    auto& d = *_data;
    if (d.revision() != d.checkedDigest || !d.form || !d.form->isValid())
    {
        d.message(tr("Check the current source and correct property errors before applying."));
        return;
    }
    if (d.inlineChannels
        && (d.description.value("inputs").toList().size() != d.inlineChannels
            || d.description.value("outputs").toList().size() != d.inlineChannels))
    {
        d.message(tr("Inline source interface must remain %1 input(s) and %1 output(s).").arg(d.inlineChannels));
        return;
    }
    if (d.inlineChannels && d.tools->validateInline)
    {
        QString error;
        if (!d.tools->validateInline(d.description, &error))
        {
            d.message(error);
            return;
        }
    }
    if (!d.inlineChannels && !_save())
    {
        return;
    }
    auto       candidate = d.baseline;
    const auto generated = d.tools->definition(d.id, d.name->text().trimmed(), d.source(), d.description);
    for (auto it = generated.begin(); it != generated.end(); ++it)
    {
        candidate.insert(it.key(), it.value());
    }
    candidate.insert("defaults", d.form->schema().activeValues(d.parameters()));
    QString error;
    if (!d.apply || !d.apply(d.baseline, candidate, &error))
    {
        if (d.inlineChannels)
        {
            d.message(tr("Diagram draft update failed: %1. The source draft is retained.").arg(error));
            d.status->setText(tr("Inline source was not applied."));
        }
        else
        {
            d.message(
                tr("Source saved, but publication failed: %1. The catalog revision remains unchanged; retry Apply after resolving the cause.")
                    .arg(error));
            d.status->setText(tr("Partial save — source saved, catalog publication failed."));
        }
        return;
    }
    if (d.inlineChannels)
    {
        d.editor->document()->setModified(false);
    }
    d.baseline        = candidate;
    d.cleanMetadata   = d.metadata();
    d.cleanParameters = d.parameters();
    d.status->setText(
        d.inlineChannels ?
            tr("Applied to diagram draft") :
            tr("Published catalog revision %1").arg(QString::fromLatin1(d.checkedDigest.toHex().left(12))));
}
void SourceEditorDialog::_test()
{
    auto& d = *_data;
    if (d.busy || d.released)
    {
        return;
    }
    if (d.checkedDigest != d.revision())
    {
        d.message(tr("Check the current source before testing."));
        return;
    }
    if (!d.form || !d.form->isValid())
    {
        d.message(tr("Correct property errors before testing."));
        return;
    }
    const QString text = d.input->toPlainText();
    QByteArray    bytes;
    if (d.format->currentIndex() == 0)
    {
        QString hex = text;
        hex.remove(QRegularExpression("\\s"));
        if (hex.size() % 2 || hex.contains(QRegularExpression("[^0-9a-fA-F]")))
        {
            d.message(tr("HEX input requires complete pairs of hexadecimal digits."));
            return;
        }
        bytes = QByteArray::fromHex(hex.toLatin1());
    }
    else
    {
        bytes = d.encoding->currentIndex() == 0 ? text.toUtf8() : text.toLatin1();
    }
    if (bytes.size() > maxSource)
    {
        d.message(tr("Test packet exceeds 2 MiB."));
        return;
    }
    auto       source = d.source();
    const auto testId = QStringLiteral("source-editor-fixture-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto       definition = d.tools->definition(testId, d.name->text(), source, d.description);
    source                = definition.value("source").toMap();
    source.remove("digest");
    definition.insert("source", source);
    auto definitions = d.testDefinitions;
    definitions.insert(testId, definition);
    QString prepareError;
    auto    scope = d.registry.scoped(definitions, &prepareError, true);
    if (!scope)
    {
        d.message(prepareError);
        return;
    }
    const auto prepared = scope->prepare(testId, d.form->values(), Processor::Limits {}, &prepareError);
    if (!prepared)
    {
        d.message(prepareError);
        return;
    }
    d.setBusy(true);
    d.cancelled          = std::make_shared<std::atomic_bool>(false);
    const auto cancelled = d.cancelled;
    const int  port      = d.port->currentData().toInt();
    const auto directory = d.workspaceDirectory.isEmpty() ? d.directory : d.workspaceDirectory;
    const int  duration  = d.startupTimeout->value() + d.packetTimeout->value();
    auto       result    = std::make_shared<QVariantMap>();
    auto       error     = std::make_shared<QString>();
    d.status->setText(tr("Testing a separate instance…"));
    auto* thread = QThread::create(
        [tools = d.tools, prepared, directory, duration, port, bytes, result, error, cancelled] {
            try
            {
                *result = ProcessorFixture::run(prepared, directory, port, bytes, duration, error.get(), cancelled);
            }
            catch (const std::exception& failure)
            {
                *error = QString::fromUtf8(failure.what());
            }
            catch (...)
            {
                *error = QStringLiteral("Source fixture failed with an unknown exception");
            }
        });
    d.jobs.append(thread);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, result, error, cancelled] {
        auto& state = *_data;
        state.setBusy(false);
        if (state.released)
        {
            return;
        }
        if (cancelled->load())
        {
            state.status->setText(tr("Source operation cancelled."));
            return;
        }
        state.output->clear();
        if (!error->isEmpty())
        {
            state.message(*error);
            state.status->setText(tr("Test failed; catalog revision unchanged."));
            return;
        }
        qsizetype total = 0;
        for (const auto& entry : result->value("outputs").toList())
        {
            const auto       output  = entry.toMap();
            const QByteArray bytes   = output.value("data").toByteArray();
            const QString    line    = tr("Port %1 · %2 bytes\nHEX: %3\nText: %4\n")
                                           .arg(output.value("port").toInt())
                                           .arg(bytes.size())
                                           .arg(QString::fromLatin1(bytes.toHex(' ')), QString::fromUtf8(bytes));
            total                   += line.size();
            if (total > 65536)
            {
                state.output->appendPlainText(tr("Output preview truncated."));
                break;
            }
            state.output->appendPlainText(line);
        }
        state.message(result->value("diagnostics").toString());
        state.status->setText(tr("Isolated test finished; no terminal transport was accessed."));
    });
    thread->start();
}
void SourceEditorDialog::_environment(int index)
{
    auto& d = *_data;
    if (d.environment || index < 0 || index >= d.tools->environmentActions.size())
    {
        return;
    }
    const auto& action = d.tools->environmentActions[index];
    QString     target;
    QStringList files;
    if (action.directory)
    {
        target = QFileDialog::getExistingDirectory(this, action.title, d.directory);
        if (target.isEmpty())
        {
            return;
        }
    }
    else
    {
        files = QFileDialog::getOpenFileNames(this, action.title, d.directory, action.fileFilter);
        if (files.isEmpty())
        {
            return;
        }
    }
    const auto arguments = action.arguments ? action.arguments(target, files) : QStringList {};
    auto*      process   = new QProcess(this);
    d.environment        = process;
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] {
        _data->message(
            (_data->diagnostics->toPlainText() + QString::fromUtf8(process->readAllStandardOutput())).right(65536));
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        _data->message(process->errorString());
        if (error == QProcess::FailedToStart)
        {
            _data->environment = nullptr;
            process->deleteLater();
        }
    });
    connect(process,
            &QProcess::finished,
            this,
            [this, process, tools = d.tools, index, target](int code, QProcess::ExitStatus) {
                _data->status->setText(tr("Environment action exited with code %1").arg(code));
                const auto& action = tools->environmentActions[index];
                if (code == 0 && action.resultingExecutable)
                {
                    const auto executable = action.resultingExecutable(target);
                    if (!executable.isEmpty())
                    {
                        _data->runtime->setText(executable);
                    }
                }
                _data->environment = nullptr;
                process->deleteLater();
            });
    d.message(tr("Explicit environment action using %1").arg(d.runtime->text()));
    process->start(d.runtime->text(), arguments);
}
