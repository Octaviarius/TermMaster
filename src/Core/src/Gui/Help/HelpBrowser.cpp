#include "NodeReferenceWidget.h"

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QHelpContentItem>
#include <QHelpContentWidget>
#include <QHelpEngine>
#include <QHelpLink>
#include <QHelpSearchEngine>
#include <QHelpSearchQueryWidget>
#include <QHelpSearchResultWidget>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextImageFormat>
#include <QToolButton>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>
#include <Termaster/Core/Gui/Help/HelpBrowser.h>
#include <Termaster/Core/Gui/Help/HelpCodeFormatter.h>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/Settings/SettingsFormModel.h>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <Termaster/Core/Gui/Settings/SettingsWidgetRegistry.h>
#include <Termaster/Core/Gui/ToolbarStyle.h>
#include <Termaster/Core/Help/NodeReference.h>
#include <functional>
#include <stdexcept>

namespace
{
constexpr qsizetype markdownLimit  = 256 * 1024;
constexpr qsizetype generatedLimit = 16 * 1024 * 1024;
constexpr qsizetype generatedCount = 64;
constexpr qint64    packageLimit   = 64 * 1024 * 1024;
constexpr qsizetype packageCount   = 128;

QUrl documentUrl(QUrl url)
{
    url.setFragment({});
    return url;
}

QUrl generatedUrl(const QString& id)
{
    QUrl url;
    url.setScheme(QStringLiteral("help-generated"));
    url.setPath(QStringLiteral("/") + id);
    return url;
}

/** Never delegates resource retrieval to QTextBrowser's filesystem loader. */
class HelpText final : public QTextBrowser
{
public:
    explicit HelpText(QHelpEngine& engine, QWidget* parent) : QTextBrowser(parent), _engine(engine)
    {
        setOpenLinks(false);
        setOpenExternalLinks(false);
    }

    QJsonObject generatedNode(const QUrl& url) const
    {
        return QJsonDocument::fromJson(_metadata.value(url)).object().value("node").toObject();
    }

    QJsonArray generatedBlocks(const QUrl& url) const
    {
        return QJsonDocument::fromJson(_metadata.value(url)).object().value("blocks").toArray();
    }

    void putGenerated(const QUrl& url, const QByteArray& html, const QJsonObject& node, const QJsonArray& blocks)
    {
        _generated.remove(url);
        const QJsonObject data {
            {  "node",   node},
            {"blocks", blocks}
        };
        _metadata.insert(url, QJsonDocument(data).toJson(QJsonDocument::Compact));
        _order.removeAll(url);
        _generated.insert(url, QByteArray(html.constData(), html.size()));
        _order.append(url);

        qsizetype total = 0;
        for (const auto& bytes : _generated)
        {
            total += bytes.size();
        }
        for (const auto& bytes : _metadata)
        {
            total += bytes.size();
        }
        while (_generated.size() > generatedCount || total > generatedLimit)
        {
            const auto oldest  = _order.takeFirst();
            total             -= _generated.value(oldest).size();
            total             -= _metadata.take(oldest).size();
            _generated.remove(oldest);
        }
    }

    QVariant loadResource(int type, const QUrl& name) override
    {
        const auto url = documentUrl(name);
        if (url.scheme() == QStringLiteral("qthelp"))
        {
            const auto bytes = _engine.fileData(url);
            if (!bytes.isEmpty() && bytes.size() <= generatedLimit)
            {
                return bytes;
            }
        }
        else if (url.scheme() == QStringLiteral("help-generated"))
        {
            const auto found = _generated.constFind(url);
            if (found != _generated.cend())
            {
                return found.value();
            }
        }
        if (type == QTextDocument::HtmlResource
            && (url.scheme() == QStringLiteral("qthelp") || url.scheme() == QStringLiteral("help-generated")))
        {
            return QByteArrayLiteral("<html><body><h1>Help page unavailable</h1>"
                                     "<p>The requested help page is no longer available.</p></body></html>");
        }
        return QByteArray();
    }

protected:
    void doSetSource(const QUrl& url, QTextDocument::ResourceType type) override
    {
        if (url.scheme() != QStringLiteral("qthelp") && url.scheme() != QStringLiteral("help-generated"))
        {
            return;
        }
        _imageSizes.clear();
        QTextBrowser::doSetSource(url, type);
        _fitImages();
    }

    void resizeEvent(QResizeEvent* event) override
    {
        QTextBrowser::resizeEvent(event);
        _fitImages();
    }

private:
    QMap<QString, QSizeF>  _imageSizes;
    bool                   _fittingImages = false;
    QHelpEngine&           _engine;
    QMap<QUrl, QByteArray> _generated;
    QMap<QUrl, QByteArray> _metadata;
    QList<QUrl>            _order;

    void _fitImages()
    {
        if (_fittingImages)
        {
            return;
        }
        _fittingImages       = true;
        const auto available = qMax(1.0, viewport()->width() - 2 * document()->documentMargin() - 8);
        for (auto block = document()->begin(); block.isValid(); block = block.next())
        {
            for (auto it = block.begin(); !it.atEnd(); ++it)
            {
                const auto fragment = it.fragment();
                if (!fragment.isValid() || !fragment.charFormat().isImageFormat())
                {
                    continue;
                }
                // Proportional text leading would add 40% of the image height as whitespace.
                if (block.length() == 2 && block.blockFormat().lineHeightType() != QTextBlockFormat::SingleHeight)
                {
                    QTextCursor cursor(block);
                    auto        layout = block.blockFormat();
                    layout.setLineHeight(0, QTextBlockFormat::SingleHeight);
                    cursor.setBlockFormat(layout);
                }
                auto       format = fragment.charFormat().toImageFormat();
                const auto name   = format.name();
                if (!_imageSizes.contains(name))
                {
                    auto    bytes = loadResource(QTextDocument::ImageResource, source().resolved(QUrl(name)))
                                        .toByteArray();
                    QBuffer buffer(&bytes);
                    buffer.open(QIODevice::ReadOnly);
                    QImageReader image(&buffer);
                    const auto   intrinsic = image.size();
                    if (!intrinsic.isValid())
                    {
                        continue;
                    }
                    const auto width  = format.width() > 0 ? format.width() : intrinsic.width();
                    const auto height = format.height() > 0 ? format.height() :
                                                              width * intrinsic.height() / intrinsic.width();
                    _imageSizes.insert(name, QSizeF(width, height));
                }
                const auto size   = _imageSizes.value(name);
                const auto ratio  = qMin(1.0, available / size.width());
                const auto width  = size.width() * ratio;
                const auto height = size.height() * ratio;
                if (!qFuzzyCompare(format.width(), width) || !qFuzzyCompare(format.height(), height))
                {
                    format.setWidth(width);
                    format.setHeight(height);
                    QTextCursor cursor(document());
                    cursor.setPosition(fragment.position());
                    cursor.setPosition(fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
                    cursor.setCharFormat(format);
                }
            }
        }
        _fittingImages = false;
    }
};

bool fail(QString* error, const QString& message)
{
    if (error)
    {
        *error = message;
    }
    return false;
}

bool copyPackage(const QString& original, const QString& destination, QString* error)
{
    QFile     source(original);
    QSaveFile snapshot(destination);
    if (!source.open(QIODevice::ReadOnly))
    {
        return fail(error, QStringLiteral("Cannot read compiled help: %1").arg(source.errorString()));
    }
    if (source.size() > packageLimit)
    {
        return fail(error, QStringLiteral("Compiled help package exceeds 64 MiB"));
    }
    if (!snapshot.open(QIODevice::WriteOnly))
    {
        return fail(error, QStringLiteral("Cannot create help snapshot: %1").arg(snapshot.errorString()));
    }

    qint64 total = 0;
    while (!source.atEnd())
    {
        const auto bytes = source.read(64 * 1024);
        if (source.error() != QFileDevice::NoError || bytes.isEmpty())
        {
            return fail(error, QStringLiteral("Cannot read compiled help: %1").arg(source.errorString()));
        }
        total += bytes.size();
        if (total > packageLimit)
        {
            return fail(error, QStringLiteral("Compiled help package exceeds 64 MiB"));
        }
        if (snapshot.write(bytes) != bytes.size())
        {
            return fail(error, QStringLiteral("Cannot write help snapshot: %1").arg(snapshot.errorString()));
        }
    }
    if (!snapshot.commit())
    {
        return fail(error, QStringLiteral("Cannot commit help snapshot: %1").arg(snapshot.errorString()));
    }
    return true;
}
} // namespace

struct HelpBrowser::Data
{
    // Engine and its workers must be destroyed before the temporary collection directory.
    QTemporaryDir                directory;
    std::unique_ptr<QHelpEngine> engine;
    HelpText*                    text       = nullptr;
    QLabel*                      location   = nullptr;
    QTabWidget*                  navigation = nullptr;
    QLabel*                      status     = nullptr;
    QPointer<ProcessorRegistry>  processors;
    NodeReferenceWidget*         nodeView = nullptr;
    QPushButton*                 guide    = nullptr;
    QString                      guideTopic;
    struct Topic
    {
        QString     id;
        QString     title;
        QString     parent;
        QString     category;
        QUrl        url;
        QJsonObject preview;
        QJsonArray  codeBlocks;
        QJsonObject node;
    };
    QTreeWidget*              contents      = nullptr;
    QToolButton*              examples      = nullptr;
    QTabBar*                  languages     = nullptr;
    QWidget*                  inspector     = nullptr;
    QVBoxLayout*              previewLayout = nullptr;
    QPlainTextEdit*           code          = nullptr;
    QWidget*                  previewWidget = nullptr;
    SettingsFormModel*        previewModel  = nullptr;
    SettingsWidgetRegistry    registry;
    std::unique_ptr<Settings> previewSettings;
    QMap<QUrl, Topic>         topics;
    QMap<QUrl, QString>       topicIds;
    QMap<QString, QString>    originalPaths;
    QMap<QString, QString>    snapshotPaths;
    QStringList               retiredSnapshots;
    QString                   currentTopic;
    QString                   error;
    bool                      indexing = false;

    void _showExample(int index)
    {
        if (index < 0)
        {
            return;
        }
        code->setPlainText(languages->tabData(index).toString());
        HelpCodeFormatter::example(*code->document(), languages->tabText(index).toLower(), code->palette());
    }

    void _cleanupRetiredSnapshots()
    {
        for (auto it = retiredSnapshots.begin(); it != retiredSnapshots.end();)
        {
            QFile snapshot(*it);
            if (!snapshot.exists() || snapshot.remove())
            {
                it = retiredSnapshots.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }
};

HelpBrowser::HelpBrowser(QWidget* parent) : QWidget(parent), _data(std::make_unique<Data>())
{
    setObjectName(QStringLiteral("helpBrowser"));
    _data->engine = std::make_unique<QHelpEngine>(_data->directory.filePath(QStringLiteral("collection.qhc")));
    _data->engine->setReadOnly(false);
    if (!_data->directory.isValid() || !_data->engine->setupData())
    {
        _data->error = tr("Cannot initialize offline help: %1").arg(_data->engine->error());
    }

    auto* layout  = new QVBoxLayout(this);
    auto* toolbar = new QHBoxLayout;
    auto* back    = new QToolButton(this);
    back->setObjectName(QStringLiteral("helpBack"));
    back->setIcon(Icons::icon(QStringLiteral("undo-2")));
    back->setToolTip(tr("Back"));
    back->setEnabled(false);
    auto* forward = new QToolButton(this);
    forward->setObjectName(QStringLiteral("helpForward"));
    forward->setIcon(Icons::icon(QStringLiteral("redo-2")));
    forward->setToolTip(tr("Forward"));
    forward->setEnabled(false);
    auto* find = new QLineEdit(this);
    find->setObjectName(QStringLiteral("helpFind"));
    find->setPlaceholderText(tr("Find in current page"));
    find->setClearButtonEnabled(true);
    find->setMaxLength(256);
    auto panelButton = [this](const QString& name, const QString& icon, const QString& label) {
        auto* button = new QToolButton(this);
        button->setObjectName(name);
        button->setIcon(Icons::icon(icon));
        button->setToolTip(label);
        button->setCheckable(true);
        ToolbarStyle::install(button);
        button->setChecked(true);
        return button;
    };
    auto* contents  = panelButton("helpToggleContents", "SidebarLeft", tr("Show contents and search results"));
    _data->examples = panelButton("helpToggleExample", "SidebarRight", tr("Show example"));
    _data->examples->setEnabled(false);
    toolbar->addWidget(contents);
    toolbar->addWidget(back);
    toolbar->addWidget(forward);
    toolbar->addStretch();
    layout->addLayout(toolbar);

    auto* splitter    = new QSplitter(this);
    _data->navigation = new QTabWidget(splitter);
    _data->navigation->setObjectName(QStringLiteral("helpNavigation"));
    _data->contents = new QTreeWidget(_data->navigation);
    _data->contents->setObjectName(QStringLiteral("helpContents"));
    _data->contents->setHeaderHidden(true);
    _data->contents->setIndentation(16);
    _data->contents->setUniformRowHeights(true);
    _data->contents->setMinimumWidth(210);
    _data->navigation->addTab(_data->contents, tr("Contents"));
    auto* searchPage   = new QWidget(_data->navigation);
    auto* searchLayout = new QVBoxLayout(searchPage);
    searchLayout->setContentsMargins(0, 0, 0, 0);
    auto* search  = _data->engine->searchEngine();
    auto* query   = search->queryWidget();
    auto* results = search->resultWidget();
    connect(contents, &QToolButton::toggled, _data->navigation, &QWidget::setVisible);
    query->setMaximumWidth(440);
    toolbar->addWidget(query, 2);
    if (auto* input = query->findChild<QLineEdit*>())
    {
        input->setPlaceholderText(tr("Search help    Ctrl+K"));
        input->setMaxLength(256);
        input->setClearButtonEnabled(true);
        auto* shortcut = new QShortcut(QKeySequence("Ctrl+K"), this);
        connect(shortcut, &QShortcut::activated, input, [input] {
            input->setFocus();
            input->selectAll();
        });
    }
    toolbar->addStretch();
    auto* pageFind = panelButton("helpToggleFind", "scan-text", tr("Find in current page (Ctrl+F)"));
    pageFind->setChecked(false);
    find->hide();
    toolbar->addWidget(find);
    toolbar->addWidget(pageFind);
    connect(pageFind, &QToolButton::toggled, find, [find](bool visible) {
        find->setVisible(visible);
        if (visible)
        {
            find->setFocus();
        }
    });
    auto* escape = new QShortcut(QKeySequence(Qt::Key_Escape), find);
    escape->setContext(Qt::WidgetShortcut);
    connect(escape, &QShortcut::activated, pageFind, [pageFind] { pageFind->setChecked(false); });

    searchLayout->addWidget(results, 1);
    _data->navigation->addTab(searchPage, tr("Search"));
    auto* article       = new QWidget(splitter);
    auto* articleLayout = new QVBoxLayout(article);
    articleLayout->setContentsMargins(0, 0, 0, 0);
    articleLayout->setSpacing(0);
    _data->location = new QLabel(tr("Reference"), article);
    _data->location->setObjectName("helpLocation");
    _data->location->setMargin(10);
    articleLayout->addWidget(_data->location);
    _data->text = new HelpText(*_data->engine, article);
    articleLayout->addWidget(_data->text, 1);
    _data->nodeView = new NodeReferenceWidget(article);
    _data->nodeView->setObjectName("helpNodeReference");
    connect(_data->nodeView, &NodeReferenceWidget::linkRequested, this, &HelpBrowser::_openUrl);
    articleLayout->addWidget(_data->nodeView, 1);
    _data->nodeView->hide();
    _data->guide = new QPushButton(article);
    _data->guide->setFlat(true);
    _data->guide->setAutoDefault(false);
    _data->guide->hide();
    articleLayout->addWidget(_data->guide, 0, Qt::AlignLeft);
    connect(_data->guide, &QPushButton::clicked, this, [this] {
        const auto links = _data->engine->documentsForIdentifier(_data->guideTopic);
        if (!links.isEmpty())
        {
            _openUrl(links.first().url);
        }
    });
    _data->location->setTextFormat(Qt::PlainText);
    _data->text->setObjectName(QStringLiteral("helpText"));
    auto articleFont = _data->text->font();
    articleFont.setPointSizeF(qMax(10.5, articleFont.pointSizeF()));
    _data->text->setFont(articleFont);
    _data->text->document()->setDocumentMargin(28);
    _data->inspector = new QWidget(splitter);
    _data->inspector->setObjectName(QStringLiteral("helpInspector"));
    _data->inspector->setMinimumWidth(280);
    auto* inspectorLayout = new QVBoxLayout(_data->inspector);
    inspectorLayout->setContentsMargins(12, 12, 12, 12);
    auto* exampleHeading = new QHBoxLayout;
    auto  headingFont    = font();
    headingFont.setBold(true);
    _data->languages = new QTabBar(_data->inspector);
    _data->languages->setObjectName("helpLanguages");
    _data->languages->setDrawBase(false);
    _data->languages->setExpanding(false);
    exampleHeading->addWidget(_data->languages);
    exampleHeading->addStretch();
    auto* copy = new QToolButton(_data->inspector);
    copy->setObjectName(QStringLiteral("helpCopyExample"));
    copy->setIcon(Icons::icon(QStringLiteral("copy")));
    copy->setToolTip(tr("Copy example"));
    exampleHeading->addWidget(copy);

    _data->code = new QPlainTextEdit(_data->inspector);
    _data->code->setObjectName(QStringLiteral("helpExample"));
    _data->code->setReadOnly(true);
    _applyPalette();
    _data->code->setFont(HelpCodeFormatter::font());
    _data->code->setTabStopDistance(QFontMetricsF(_data->code->font()).horizontalAdvance(QLatin1Char(' ')) * 4);
    _data->code->setLineWrapMode(QPlainTextEdit::WidgetWidth);

    auto* previewLabel = new QLabel(tr("Live preview"), _data->inspector);
    previewLabel->setFont(headingFont);
    inspectorLayout->addWidget(previewLabel);
    auto* explanation = new QLabel(
        tr("Try the controls. Changes stay in this example and never affect application settings. Code is not executed."),
        _data->inspector);
    explanation->setWordWrap(true);

    _data->previewLayout = new QVBoxLayout;
    inspectorLayout->addLayout(_data->previewLayout, 1);
    inspectorLayout->addWidget(explanation);
    inspectorLayout->addLayout(exampleHeading);
    inspectorLayout->addWidget(_data->code, 3);
    connect(_data->examples, &QToolButton::toggled, _data->inspector, &QWidget::setVisible);
    connect(_data->languages, &QTabBar::currentChanged, this, [this](int index) { _data->_showExample(index); });
    _data->inspector->hide();
    connect(copy, &QToolButton::clicked, this, [this] {
        QApplication::clipboard()->setText(_data->code->toPlainText());
    });
    auto* zoomIn  = new QShortcut(QKeySequence::ZoomIn, this);
    auto* zoomOut = new QShortcut(QKeySequence::ZoomOut, this);
    auto* smaller = new QToolButton(this);
    auto* reset   = new QToolButton(this);
    auto* larger  = new QToolButton(this);
    smaller->setText(QStringLiteral("\u2212"));
    smaller->setToolTip(tr("Zoom out"));
    larger->setText("+");
    larger->setToolTip(tr("Zoom in"));
    reset->setText("100%");
    reset->setToolTip(tr("Reset text size"));
    for (auto* button : {smaller, reset, larger})
    {
        ToolbarStyle::install(button);
    }
    toolbar->addWidget(smaller);
    toolbar->addWidget(reset);
    toolbar->addWidget(larger);
    toolbar->addWidget(_data->examples);
    const auto baseSize = articleFont.pointSizeF();
    auto       zoom     = [this, reset, baseSize](int delta) {
        auto current = _data->text->font();
        auto size    = delta ? qBound(baseSize - 4, current.pointSizeF() + delta, baseSize + 12) : baseSize;
        current.setPointSizeF(size);
        _data->text->setFont(current);
        _data->nodeView->setArticleFont(current);
        reset->setText(QString::number(qRound(100 * size / baseSize)) + "%");
    };
    connect(zoomIn, &QShortcut::activated, this, [zoom] { zoom(1); });
    connect(zoomOut, &QShortcut::activated, this, [zoom] { zoom(-1); });
    connect(smaller, &QToolButton::clicked, this, [zoom] { zoom(-1); });
    connect(larger, &QToolButton::clicked, this, [zoom] { zoom(1); });
    connect(reset, &QToolButton::clicked, this, [zoom] { zoom(0); });
    for (auto* button : findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly))
    {
        button->setAutoRaise(true);
        button->setMinimumSize(30, 30);
    }
    splitter->setChildrenCollapsible(false);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setStretchFactor(2, 0);
    splitter->setSizes({275, 720, 390});
    layout->addWidget(splitter, 1);
    _data->status = new QLabel(this);
    _data->status->setObjectName(QStringLiteral("helpStatus"));
    _data->status->setWordWrap(true);
    layout->addWidget(_data->status);

    connect(back, &QToolButton::clicked, _data->text, &QTextBrowser::backward);
    connect(forward, &QToolButton::clicked, _data->text, &QTextBrowser::forward);
    connect(_data->text, &QTextBrowser::backwardAvailable, back, &QToolButton::setEnabled);
    connect(_data->text, &QTextBrowser::forwardAvailable, forward, &QToolButton::setEnabled);
    connect(_data->text, &QTextBrowser::anchorClicked, this, &HelpBrowser::_openUrl);
    connect(_data->contents, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item) {
        if (item && item->data(0, Qt::UserRole).canConvert<QUrl>())
        {
            _openUrl(item->data(0, Qt::UserRole).toUrl());
        }
    });
    connect(results, &QHelpSearchResultWidget::requestShowLink, this, &HelpBrowser::_openUrl);
    connect(query, &QHelpSearchQueryWidget::search, this, [this, search, query, contents] {
        contents->setChecked(true);
        _data->navigation->setCurrentIndex(1);
        search->search(query->searchInput().left(256));
    });
    connect(search, &QHelpSearchEngine::indexingStarted, this, [this] {
        _data->indexing = true;
        _updateStatus();
    });
    connect(search, &QHelpSearchEngine::indexingFinished, this, [this] {
        _data->_cleanupRetiredSnapshots();
        _data->indexing = false;
        _updateStatus();
    });
    connect(search, &QHelpSearchEngine::searchingFinished, this, [this] { _data->_cleanupRetiredSnapshots(); });
    connect(_data->text, &QTextBrowser::sourceChanged, this, [this](const QUrl& url) {
        _data->currentTopic = _data->topicIds.value(documentUrl(url), url.toString());
        _updatePreview(url);
        _updateStatus();
    });
    connect(find, &QLineEdit::returnPressed, this, [this, find] {
        if (find->text().isEmpty())
        {
            return;
        }
        if (!_data->nodeView->isHidden())
        {
            _data->nodeView->findText(find->text());
            return;
        }
        if (!_data->text->find(find->text()))
        {
            auto cursor = _data->text->textCursor();
            cursor.movePosition(QTextCursor::Start);
            _data->text->setTextCursor(cursor);
            _data->text->find(find->text());
        }
    });
    auto* findShortcut = new QShortcut(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, this, [find, pageFind] {
        pageFind->setChecked(true);
        find->setFocus();
        find->selectAll();
    });
    connect(_data->engine->contentModel(), &QHelpContentModel::contentsCreated, this, &HelpBrowser::_rebuildNavigation);
    _updateStatus();
}

void HelpBrowser::_applyPalette()
{
    const auto colors         = palette();
    const auto paper          = colors.base().color().name();
    const auto ink            = colors.text().color().name();
    const auto accent         = colors.link().color().name();
    const auto codeBackground = colors.alternateBase().color().name();
    const auto border         = colors.mid().color().name();
    _data->text->setStyleSheet(
        QString("QTextBrowser#helpText { background: %1; color: %2; border: 1px solid %3; }").arg(paper, ink, border));
    _data->text->document()->setDefaultStyleSheet(
        QStringLiteral(
            "body { line-height: 140%; color: %1; } "
            "h1 { color: %1; font-size: 185%; margin-top: 12px; margin-bottom: 22px; } "
            "h2 { color: %1; font-size: 140%; margin-top: 24px; margin-bottom: 12px; } "
            "h3 { color: %2; margin-top: 20px; } p, li { margin-top: 8px; margin-bottom: 10px; } "
            "pre { background-color: %4; color: %1; margin-top: 12px; margin-bottom: 12px; white-space: pre-wrap; } "
            "code { background-color: %4; color: %2; font-family: Consolas; } "
            "th { background-color: %4; color: %2; } td, th { padding: 8px; } "
            "a { color: %2; text-decoration: none; } hr { background-color: %3; height: 1px; } ")
            .arg(ink, accent, border, codeBackground));
    _data->contents->setStyleSheet(
        QString("QTreeWidget#helpContents { background: %1; border: 1px solid %2; padding: 6px; } "
                "QTreeWidget#helpContents::item { padding: 6px 2px; } "
                "QTreeWidget#helpContents::item:selected { background: %3; color: %4; }")
            .arg(codeBackground, border, colors.highlight().color().name(), colors.highlightedText().color().name()));
    _data->location->setStyleSheet(QString("background: %1; color: %2; padding-left: 18px;").arg(paper, ink));
    _data->inspector->setStyleSheet(
        QString("QWidget#helpInspector { background: %1; border: 1px solid %2; color: %3; }").arg(paper, border, ink));
    _data->code->setStyleSheet(
        QString("QPlainTextEdit { background: %1; color: %2; border: 1px solid %3; border-radius: 5px; padding: 8px; }")
            .arg(codeBackground, ink, border));
}

void HelpBrowser::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() != QEvent::PaletteChange || !_data->code)
    {
        return;
    }
    _applyPalette();
    auto* text = _data->text;
    if (!text->source().isEmpty())
    {
        // Reparse article CSS without recreating the interactive example.
        const QSignalBlocker blocker(text);
        const int            position       = text->verticalScrollBar()->value();
        const int            anchor         = text->textCursor().anchor();
        const int            cursorPosition = text->textCursor().position();
        text->reload();
        _formatArticle(documentUrl(text->source()));
        QTextCursor cursor(text->document());
        const int   last = text->document()->characterCount() - 1;
        cursor.setPosition(qMin(anchor, last));
        cursor.setPosition(qMin(cursorPosition, last), QTextCursor::KeepAnchor);
        text->setTextCursor(cursor);
        text->verticalScrollBar()->setValue(position);
    }
    const int index = _data->languages->currentIndex();
    if (index >= 0)
    {
        HelpCodeFormatter::example(*_data->code->document(), _data->languages->tabText(index).toLower(), palette());
    }
}

HelpBrowser::~HelpBrowser()
{
    _clearPreview();
    auto* search = _data->engine->searchEngine();
    search->cancelSearching();
    search->cancelIndexing();
    disconnect(search, nullptr, this, nullptr);
    // Delete consumers before their engine/model and let Qt Help join owned workers.
    delete _data->navigation;
    delete _data->text;
    _data->engine.reset();
    _data->_cleanupRetiredSnapshots();
}

bool HelpBrowser::addDocumentation(const QString& qch, QString* error)
{
    if (!QFileInfo(qch).isAbsolute() || !QFileInfo(qch).isFile())
    {
        return fail(error, tr("Compiled help file must exist at an absolute path: %1").arg(qch));
    }
    if (!_data->directory.isValid())
    {
        return fail(error, tr("The owned help snapshot directory is unavailable"));
    }
    const auto originalPath = QFileInfo(qch).canonicalFilePath();
    if (QFileInfo(originalPath).size() > packageLimit)
    {
        return fail(error, tr("Compiled help package exceeds 64 MiB"));
    }
    const auto namespaceName = QHelpEngine::namespaceName(qch);
    if (namespaceName.isEmpty())
    {
        return fail(error, tr("Invalid compiled help file: %1").arg(qch));
    }
    if (_data->engine->registeredDocumentations().contains(namespaceName))
    {
        if (QFileInfo(_data->originalPaths.value(namespaceName)) != QFileInfo(originalPath))
        {
            return fail(error, tr("Help namespace is already registered: %1").arg(namespaceName));
        }
        if (error)
        {
            error->clear();
        }
        return true;
    }
    _data->_cleanupRetiredSnapshots();
    if (_data->snapshotPaths.size() + _data->retiredSnapshots.size() >= packageCount)
    {
        return fail(error, tr("The limit of 128 active or retiring help snapshots has been reached"));
    }

    const auto snapshot = _data->directory.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)
                                                    + QStringLiteral(".qch"));
    if (!copyPackage(originalPath, snapshot, error))
    {
        return false;
    }
    if (QHelpEngine::namespaceName(snapshot) != namespaceName)
    {
        _data->retiredSnapshots.append(snapshot);
        _data->_cleanupRetiredSnapshots();
        return fail(error, tr("Compiled help changed while its snapshot was being created"));
    }
    if (!_data->engine->registerDocumentation(snapshot))
    {
        _data->retiredSnapshots.append(snapshot);
        _data->_cleanupRetiredSnapshots();
        return fail(error, _data->engine->error());
    }
    _data->originalPaths.insert(namespaceName, originalPath);
    _data->snapshotPaths.insert(namespaceName, snapshot);
    _rebuildNavigation();
    _data->engine->contentModel()->createContentsForCurrentFilter();
    _data->engine->searchEngine()->scheduleIndexDocumentation();
    if (error)
    {
        error->clear();
    }
    _updateStatus();
    return true;
}

bool HelpBrowser::removeDocumentation(const QString& namespaceName, QString* error)
{
    _clearPreview();
    if (!_data->engine->unregisterDocumentation(namespaceName))
    {
        return fail(error, _data->engine->error());
    }
    _data->engine->searchEngine()->cancelSearching();
    _data->engine->searchEngine()->cancelIndexing();
    _data->originalPaths.remove(namespaceName);
    _rebuildNavigation();
    const auto snapshot = _data->snapshotPaths.take(namespaceName);
    if (!snapshot.isEmpty())
    {
        _data->retiredSnapshots.append(snapshot);
    }
    // Native workers may still be closing their independent SQLite readers. Retry on completion;
    // active and retiring files share the same bound, and final cleanup follows worker shutdown.
    _data->_cleanupRetiredSnapshots();
    // An already rendered QTextDocument remains an owned copy. Stale navigation is discarded.
    _data->text->clearHistory();
    _data->engine->contentModel()->createContentsForCurrentFilter();
    _data->engine->searchEngine()->cancelSearching();
    _data->engine->searchEngine()->scheduleIndexDocumentation();
    for (auto it = _data->topicIds.begin(); it != _data->topicIds.end();)
    {
        if (it.key().host() == namespaceName)
        {
            it = _data->topicIds.erase(it);
        }
        else
        {
            ++it;
        }
    }
    if (error)
    {
        error->clear();
    }
    _updateStatus();
    return true;
}

QStringList HelpBrowser::namespaces() const
{
    return _data->engine->registeredDocumentations();
}

void HelpBrowser::setProcessorRegistry(ProcessorRegistry* registry)
{
    if (_data->processors)
    {
        disconnect(_data->processors, nullptr, this, nullptr);
    }
    _data->processors = registry;
    if (registry)
    {
        connect(registry, &ProcessorRegistry::changed, this, &HelpBrowser::_rebuildNavigation, Qt::QueuedConnection);
        connect(registry, &QObject::destroyed, this, &HelpBrowser::_rebuildNavigation, Qt::QueuedConnection);
    }
    _rebuildNavigation();
}

bool HelpBrowser::openTopic(const QString& id)
{
    const auto generated = generatedUrl(id);
    if (_data->topics.contains(generated))
    {
        _openUrl(generated);
        return true;
    }
    const auto links = _data->engine->documentsForIdentifier(id);
    if (links.isEmpty())
    {
        openGenerated(
            id,
            tr("Help topic unavailable"),
            tr("This help topic is unavailable. Its documentation may be missing or its provider has been removed."));
        return false;
    }
    const auto url = links.first().url;
    _data->topicIds.insert(documentUrl(url), QString(id.constData(), id.size()));
    while (_data->topicIds.size() > 256)
    {
        _data->topicIds.erase(_data->topicIds.begin());
    }
    _openUrl(url);
    return true;
}

void HelpBrowser::openGenerated(const QString&     id,
                                const QString&     title,
                                const QString&     markdown,
                                const QJsonObject& node)
{
    QTextDocument document;
    document.setResourceProvider([](const QUrl&) -> QVariant { return QByteArray(); });
    const auto content = markdown.toUtf8().size() <= markdownLimit ?
                             markdown :
                             tr("This generated help page exceeds the supported size limit.");
    document.setMarkdown(QStringLiteral("# %1\n\n%2").arg(title.left(1024), content),
                         QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub)
                             | QTextDocument::MarkdownNoHTML);
    document.setMetaInformation(QTextDocument::DocumentTitle, title.left(1024));
    document.setDefaultFont(_data->text->font());
    const auto blocks = HelpCodeFormatter::codeBlocks(document);
    const auto url    = generatedUrl(id.left(256));
    _data->text->putGenerated(url, document.toHtml().toUtf8(), node, blocks);
    _data->topicIds.insert(documentUrl(url), QString(id.constData(), id.size()));
    while (_data->topicIds.size() > 256)
    {
        _data->topicIds.erase(_data->topicIds.begin());
    }
    if (_data->text->source() == url)
    {
        _data->text->reload();
    }
    else
    {
        _data->text->setSource(url, QTextDocument::HtmlResource);
    }
    _data->currentTopic = QString(id.constData(), id.size());
}

QString HelpBrowser::currentTopic() const
{
    return _data->currentTopic;
}

QHelpEngine& HelpBrowser::engine()
{
    return *_data->engine;
}

void HelpBrowser::_openUrl(const QUrl& requested)
{
    auto url = requested;
    if (url.isRelative())
    {
        url = _data->text->source().resolved(url);
    }
    if (url.scheme() == QStringLiteral("http") || url.scheme() == QStringLiteral("https"))
    {
        emit externalLinkRequested(url);
        return;
    }
    if (url.scheme() == QStringLiteral("help"))
    {
        openTopic(url.path());
        return;
    }
    if (url.scheme() == QStringLiteral("qthelp"))
    {
        if (_data->engine->findFile(url).isEmpty())
        {
            openGenerated(url.toString(), tr("Help page unavailable"), tr("The requested help page is unavailable."));
            return;
        }
        if (_data->text->source() != url)
        {
            _data->text->setSource(url, QTextDocument::HtmlResource);
        }
        return;
    }
    if (url.scheme() == QStringLiteral("help-generated"))
    {
        if (_data->topics.contains(url))
        {
            const auto topic = _data->topics.value(url);
            openGenerated(topic.id, topic.title, tr("This processor is no longer available in the active catalog."));
            return;
        }
        _data->text->setSource(url, QTextDocument::HtmlResource);
    }
}

void HelpBrowser::_updateStatus()
{
    auto       message = _data->error;
    const auto source  = _data->text->source();
    if (source.scheme() == QStringLiteral("qthelp") && !namespaces().contains(source.host()))
    {
        message = tr("This provider is unavailable. The displayed page is a retained copy.");
    }
    if (_data->indexing)
    {
        if (!message.isEmpty())
        {
            message += QLatin1Char(' ');
        }
        message += tr("Updating help search index...");
    }
    _data->status->setText(message);
    _data->status->setVisible(!message.isEmpty());
}

void HelpBrowser::_clearPreview()
{
    delete _data->previewWidget;
    _data->previewWidget = nullptr;
    delete _data->previewModel;
    _data->previewModel = nullptr;
    _data->previewSettings.reset();
    _data->examples->setEnabled(false);
    _data->inspector->hide();
}

void HelpBrowser::_formatArticle(const QUrl& url)
{
    const auto blocks = url.scheme() == "help-generated" ? _data->text->generatedBlocks(url) :
                                                           _data->topics.value(url).codeBlocks;
    HelpCodeFormatter::article(*_data->text->document(), blocks, palette());
}

void HelpBrowser::_updatePreview(const QUrl& source)
{
    _clearPreview();
    const auto url   = documentUrl(source.isEmpty() ? _data->text->source() : source);
    const auto topic = _data->topics.value(url);
    _formatArticle(url);
    if (!topic.id.isEmpty())
    {
        _data->currentTopic = topic.id;
        _data->location->setText(topic.category + " / " + topic.title);
        const QSignalBlocker blocker(_data->contents);
        const auto           items = _data->contents->findItems(topic.title, Qt::MatchExactly | Qt::MatchRecursive);
        for (auto* item : items)
        {
            if (item->data(0, Qt::UserRole).toUrl() == url)
            {
                QStringList path;
                for (auto* parent = item; parent; parent = parent->parent())
                {
                    path.prepend(parent->text(0));
                }
                _data->location->setText(path.join(QStringLiteral("  /  ")));
                _data->contents->setCurrentItem(item);
                break;
            }
        }
    }
    if (topic.id.isEmpty())
    {
        _data->location->setText(tr("Reference"));
    }
    auto node = url.scheme() == "help-generated" ? _data->text->generatedNode(url) : topic.node;
    if (node.contains("nodeFile"))
    {
        const auto bytes = _data->engine->fileData(url.resolved(QUrl(node.value("nodeFile").toString())));
        node             = bytes.size() <= generatedLimit ? QJsonDocument::fromJson(bytes).object() : QJsonObject {};
        if (topic.id != "processor." + node.value("id").toString() || node.value("fields").toArray().size() > 4096
            || node.value("inputs").toArray().size() > 32 || node.value("outputs").toArray().size() > 32)
        {
            node = {};
        }
    }
    _data->guideTopic = node.value("guide").toString();
    if (!node.isEmpty() && topic.id.isEmpty())
    {
        _data->location->setText(tr("Data processing / %1").arg(node.value("title").toString()));
    }
    if (node.isEmpty() && _data->processors && url.scheme() == "help-generated" && topic.id.startsWith("processor."))
    {
        if (const auto type = _data->processors->type(topic.id.mid(10)))
        {
            node              = NodeReference::describe(*_data->processors, *type);
            _data->guideTopic = type->editor.value("helpTopic").toString();
            if (_data->guideTopic.isEmpty() && !_data->engine->documentsForIdentifier(topic.id).isEmpty())
            {
                _data->guideTopic = topic.id;
            }
        }
    }
    _data->guide->hide();
    _data->text->setVisible(node.isEmpty());
    _data->nodeView->setVisible(!node.isEmpty());
    if (!node.isEmpty())
    {
        QJsonObject labels;
        for (const auto& id : node.value("related").toArray())
        {
            const auto key   = "processor." + id.toString();
            const auto links = _data->engine->documentsForIdentifier(key);
            if (!links.isEmpty())
            {
                labels.insert(id.toString(), links.first().title);
            }
            else if (_data->topics.contains(generatedUrl(key)))
            {
                labels.insert(id.toString(), _data->topics.value(generatedUrl(key)).title);
            }
        }
        node.insert("relatedLabels", labels);
        _data->nodeView->setArticleFont(_data->text->font());
        _data->nodeView->setNode(node);
        const auto links = _data->engine->documentsForIdentifier(_data->guideTopic);
        if (!_data->guideTopic.isEmpty() && !links.isEmpty())
        {
            _data->guide->setText(tr("Open guide: %1").arg(links.first().title));
            _data->guide->show();
        }
        return;
    }
    if (topic.preview.isEmpty())
    {
        return;
    }
    auto* tabs = _data->languages;
    {
        const QSignalBlocker blocker(tabs);
        while (tabs->count())
        {
            tabs->removeTab(0);
        }
        const auto primary    = topic.preview.value("language").toString();
        auto       addExample = [tabs](const QString& language, const QString& code) {
            const int index = tabs->addTab(language == "python" ? "Python" : "YAML");
            tabs->setTabData(index, code);
        };
        addExample(primary, topic.preview.value("code").toString());
        for (const auto& block : topic.codeBlocks)
        {
            const auto object   = block.toObject();
            const auto language = object.value("language").toString();
            if (language != primary && (language == "python" || language == "yaml"))
            {
                addExample(language, object.value("text").toString());
                break;
            }
        }
    }
    _data->_showExample(0);
    _data->examples->setEnabled(true);
    _data->inspector->setVisible(_data->examples->isChecked());
    try
    {
        const auto schemaValue = topic.preview.value("schema");
        const auto values      = topic.preview.value("values");
        const auto language    = topic.preview.value("language").toString();
        if (!schemaValue.isObject() || !values.isObject() || !topic.preview.value("code").isString()
            || (language != "python" && language != "yaml")
            || schemaValue.toObject().value("type").toString() != "object"
            || !schemaValue.toObject().value("properties").isObject()
            || schemaValue.toObject().value("properties").toObject().size() > 32)
        {
            throw std::invalid_argument("Invalid or oversized preview descriptor");
        }
        const QJsonObject envelope {
            {    "version",                                        1},
            {       "type",              "termaster.settings-schema"},
            {"description",                  "Isolated help example"},
            {    "content", topic.preview.value("schema").toObject()}
        };
        auto schema            = std::make_shared<SettingsSchema>(QJsonDocument(envelope).toJson());
        _data->previewSettings = std::make_unique<Settings>(_data->directory.filePath("preview-unused.yaml"));
        auto    target         = _data->previewSettings->node("");
        QString error;
        for (const auto& field : schema->fields())
        {
            const auto values = topic.preview.value("values").toObject();
            if (values.contains(field.key)
                && !target.setValue(field.settingsPath, values.value(field.key).toVariant(), &error))
            {
                throw std::runtime_error(error.toStdString());
            }
        }
        _data->previewModel  = new SettingsFormModel(schema, target, this);
        _data->previewWidget = new SettingsFormWidget(*_data->previewModel, _data->registry, _data->inspector);
        _data->previewWidget->setObjectName(QStringLiteral("helpLivePreview"));
        _data->previewLayout->addWidget(_data->previewWidget);
    }
    catch (const std::exception& exception)
    {
        delete _data->previewModel;
        _data->previewModel = nullptr;
        _data->previewSettings.reset();
        auto* error = new QLabel(tr("Preview unavailable: %1").arg(QString::fromUtf8(exception.what())),
                                 _data->inspector);
        error->setWordWrap(true);
        error->setTextFormat(Qt::PlainText);
        _data->previewWidget = error;
        _data->previewLayout->addWidget(error);
    }
}

void HelpBrowser::_rebuildNavigation()
{
    const QSignalBlocker blocker(_data->contents);
    _data->contents->clear();
    _data->topics.clear();
    QMap<QString, QTreeWidgetItem*> categories;
    const QStringList categoryNames {"Getting started", "Terminals", "Data processing", "Development", "Reference"};
    for (const auto& category : categoryNames)
    {
        auto* item = new QTreeWidgetItem(_data->contents, {category});
        auto  font = item->font(0);
        font.setBold(true);
        item->setFont(0, font);
        item->setIcon(0, Icons::icon("folder-open"));
        categories.insert(category, item);
    }
    QTreeWidgetItem* processorRoot = nullptr;
    QSet<QString>    compiledNodes;
    QSet<QString>    indexedNamespaces;
    for (const auto& ns : namespaces())
    {
        QUrl index;
        index.setScheme("qthelp");
        index.setHost(ns);
        index.setPath("/doc/navigation.json");
        const auto bytes = _data->engine->fileData(index);
        if (bytes.isEmpty() || bytes.size() > 4 * 1024 * 1024)
        {
            continue;
        }
        const auto envelope = QJsonDocument::fromJson(bytes).object();
        if (envelope.value("version").toInt() != 1 || envelope.value("type").toString() != "termaster.help-navigation")
        {
            continue;
        }
        const auto records = envelope.value("content").toObject().value("topics").toArray();
        if (records.size() > 1024)
        {
            continue;
        }
        indexedNamespaces.insert(ns);
        QMap<QString, QTreeWidgetItem*> items;
        QMap<QString, QString>          parents;
        QMap<QString, QString>          groups;
        for (const auto& entry : records)
        {
            const auto record = entry.toObject();
            const auto id     = record.value("id").toString();
            const auto title  = record.value("title").toString();
            const auto file   = record.value("file").toString();
            if (id.isEmpty() || id.size() > 256 || title.isEmpty() || title.size() > 1024 || items.contains(id)
                || !QRegularExpression("^[A-Za-z0-9_-]+[.]html$").match(file).hasMatch())
            {
                continue;
            }
            auto url = index;
            url.setPath("/doc/" + file);
            if (_data->engine->findFile(url).isEmpty())
            {
                continue;
            }
            auto preview = record.value("preview").toObject();
            if (QJsonDocument(preview).toJson(QJsonDocument::Compact).size() > 64 * 1024)
            {
                preview = {};
            }
            const auto category = record.value("category").toString();
            auto       blocks   = record.value("codeBlocks").toArray();
            if (blocks.size() > 1024 || QJsonDocument(blocks).toJson(QJsonDocument::Compact).size() > 512 * 1024)
            {
                blocks = {};
            }
            QJsonObject node;
            if (id.startsWith("processor.") && record.value("nodeFile").toString() == file + ".json")
            {
                node.insert("nodeFile", file + ".json");
                compiledNodes.insert(id);
            }
            _data->topics.insert(url,
                                 {id, title, record.value("parent").toString(), category, url, preview, blocks, node});
            auto* item = new QTreeWidgetItem(QStringList {title});
            item->setData(0, Qt::UserRole, url);
            item->setToolTip(0, title);
            item->setIcon(0, Icons::icon("Article"));
            if (id == "processing.nodes")
            {
                processorRoot = item;
            }
            items.insert(id, item);
            parents.insert(id, record.value("parent").toString());
            groups.insert(id, category);
        }
        // Detect ancestry cycles before assigning ownership to tree items.
        for (auto it = items.cbegin(); it != items.cend(); ++it)
        {
            auto          parent = parents.value(it.key());
            QSet<QString> seen {it.key()};
            auto          ancestor = parent;
            while (items.contains(ancestor) && !seen.contains(ancestor))
            {
                seen.insert(ancestor);
                ancestor = parents.value(ancestor);
            }
            if (items.contains(parent) && !seen.contains(ancestor) && groups.value(parent) == groups.value(it.key()))
            {
                items.value(parent)->addChild(it.value());
            }
            else
            {
                categories.value(groups.value(it.key()), categories.value("Reference"))->addChild(it.value());
            }
        }
    }
    if (_data->processors)
    {
        for (const auto& type : _data->processors->types())
        {
            const auto id = "processor." + type.id;
            if (compiledNodes.contains(id) || id.size() > 256 || type.editor.contains("inlineOwner"))
            {
                continue;
            }
            const auto url  = generatedUrl(id);
            auto*      item = new QTreeWidgetItem(processorRoot ? processorRoot : categories.value("Data processing"),
                                                  {type.title});
            item->setIcon(0, Icons::icon("Article"));
            item->setData(0, Qt::UserRole, url);
            item->setToolTip(0, type.id);
            _data->topics.insert(url, {id, type.title, "processing.nodes", "Data processing", url, {}, {}, {}});
        }
    }
    // Ordinary third-party QCH packages retain their native table of contents.
    qsizetype                                                      fallbackCount = 0;
    std::function<void(const QModelIndex&, QTreeWidgetItem*, int)> appendNative;
    appendNative = [&](const QModelIndex& parent, QTreeWidgetItem* owner, int depth) {
        if (depth > 32 || fallbackCount >= 1024)
        {
            return;
        }
        auto* model = _data->engine->contentModel();
        for (int row = 0; row < model->rowCount(parent) && fallbackCount < 1024; ++row)
        {
            const auto  index  = model->index(row, 0, parent);
            const auto* native = model->contentItemAt(index);
            if (!native)
            {
                continue;
            }
            auto* next = owner;
            if (!indexedNamespaces.contains(native->url().host()))
            {
                next = new QTreeWidgetItem(owner, {native->title().left(1024)});
                next->setData(0, Qt::UserRole, native->url());
                ++fallbackCount;
            }
            appendNative(index, next, depth + 1);
        }
    };
    appendNative({}, categories.value("Reference"), 0);
    for (auto* category : categories)
    {
        category->setHidden(category->childCount() == 0);
        category->setExpanded(true);
    }
    _updatePreview();
}
