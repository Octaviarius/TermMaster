#include "NodeReferenceWidget.h"

#include "NodeDiagram.h"

#include <QBuffer>
#include <QHeaderView>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextImageFormat>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <Termaster/Core/Help/NodeDocumentation.h>

namespace
{
/** Documentation images are served exclusively from the current immutable record. */
class ArticleText final : public QTextBrowser
{
public:
    explicit ArticleText(QWidget* parent, bool embedded = false) : QTextBrowser(parent), _embedded(embedded)
    {
        setOpenLinks(false);
        setOpenExternalLinks(false);
        if (embedded)
        {
            setFrameShape(QFrame::NoFrame);
            setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            document()->setDocumentMargin(0);
        }
    }
    void setAssets(const QJsonObject& assets)
    {
        _assets = assets;
        _pixels = 0;
    }
    QVariant loadResource(int type, const QUrl& url) override
    {
        if (type != QTextDocument::ImageResource || !url.isRelative() || !url.authority().isEmpty())
        {
            return QByteArray {};
        }
        const auto key = url.path();
        if (!_assets.contains(key))
        {
            return QByteArray {};
        }
        QBuffer source;
        source.setData(
            QByteArray::fromBase64(_assets.value(key).toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors));
        source.open(QIODevice::ReadOnly);
        QImageReader reader(&source);
        const auto   format = reader.format();
        if (format != "png" && format != "jpeg")
        {
            return QByteArray {};
        }
        const auto size = reader.size();
        if (size.isEmpty() || size.width() > 8192 || size.height() > 8192
            || (_pixels += qint64(size.width()) * size.height()) > 16000000)
        {
            return QByteArray {};
        }
        return reader.read();
    }
    void fit()
    {
        if (!_embedded || _fitting)
        {
            return;
        }
        _fitting            = true;
        const int available = qMax(1, viewport()->width());
        for (auto block = document()->begin(); block.isValid(); block = block.next())
        {
            for (auto it = block.begin(); !it.atEnd(); ++it)
            {
                const auto fragment = it.fragment();
                if (!fragment.charFormat().isImageFormat())
                {
                    continue;
                }
                auto format = fragment.charFormat().toImageFormat();
                const auto
                    image = document()->resource(QTextDocument::ImageResource, QUrl(format.name())).value<QImage>();
                if (image.isNull())
                {
                    continue;
                }
                const auto width = qMin(available, image.width());
                if (format.width() == width)
                {
                    continue;
                }
                format.setWidth(width);
                format.setHeight(double(width) * image.height() / image.width());
                QTextCursor cursor(document());
                cursor.setPosition(fragment.position());
                cursor.setPosition(fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
                cursor.setCharFormat(format);
            }
        }
        document()->setTextWidth(available);
        setFixedHeight(qCeil(document()->size().height()) + 4);
        _fitting = false;
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QTextBrowser::resizeEvent(event);
        fit();
    }

private:
    QJsonObject _assets;
    qint64      _pixels   = 0;
    bool        _embedded = false;
    bool        _fitting  = false;
};
constexpr auto markdownFeatures = QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub)
                                | QTextDocument::MarkdownNoHTML;

QString jsonText(const QJsonValue& value)
{
    if (value.isString())
    {
        return value.toString();
    }
    const auto bytes = QJsonDocument(QJsonArray {value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(bytes.mid(1, bytes.size() - 2));
}
QString safe(const QString& text)
{
    return text.toHtmlEscaped();
}
} // namespace

NodeReferenceWidget::NodeReferenceWidget(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    _scroll = new QScrollArea(this);
    _scroll->setWidgetResizable(true);
    auto* page = new QWidget;
    page->setObjectName("helpNodePage");
    auto* article = new QVBoxLayout(page);
    _article      = article;
    article->setContentsMargins(28, 22, 28, 28);
    article->setSpacing(14);
    _title = new QLabel(page);
    _title->setTextFormat(Qt::RichText);
    _title->setWordWrap(true);
    _description = new QLabel(page);
    _description->setTextFormat(Qt::PlainText);
    _description->setWordWrap(true);
    _block = new NodeDiagram(page);

    article->addWidget(_title);
    article->addWidget(_description);
    article->addWidget(_block);
    _heading = new QLabel(tr("Parameters"), page);
    article->addWidget(_heading);
    _split = new QSplitter(page);

    _parameters = new QTreeWidget(_split);
    _parameters->setObjectName("helpNodeParameters");
    _parameters->setHeaderLabels({tr("Parameter"), tr("Default")});
    _parameters->setRootIsDecorated(false);
    _parameters->setWordWrap(true);
    _parameters->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    _parameters->header()->setSectionResizeMode(1, QHeaderView::Interactive);
    _parameters->header()->setStretchLastSection(false);
    _parameters->setColumnWidth(1, 100);
    _parameters->setIndentation(10);
    _details = new ArticleText(_split);
    connect(_details, &QTextBrowser::anchorClicked, this, &NodeReferenceWidget::linkRequested);
    _details->document()->setDocumentMargin(16);
    _details->setObjectName("helpNodeDetails");
    _details->setOpenLinks(false);
    _split->setChildrenCollapsible(false);
    _split->setSizes({320, 420});
    _split->setMinimumHeight(340);
    article->addWidget(_split, 1);
    _scroll->setWidget(page);
    layout->addWidget(_scroll);
    _applyPalette();
    connect(_parameters, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item) { _select(item); });
    setArticleFont(font());
}

void NodeReferenceWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && _scroll->widget())
    {
        _applyPalette();
    }
}

void NodeReferenceWidget::_applyPalette()
{
    const auto colors = palette();
    _scroll->widget()->setStyleSheet(
        QString(
            "QWidget#helpNodePage, QLabel, QTextBrowser, QTreeWidget { background:%1; color:%2; } QTreeWidget::item { padding:6px 3px; } QTreeWidget::item:selected { background:%5; color:%6; } QHeaderView::section {background:%3; color:%7; padding:6px; border:none; } QTreeWidget,QTextBrowser#helpNodeDetails {border:1px solid %4;} QTextBrowser#helpNodeProse {border:none;}")
            .arg(colors.base().color().name(),
                 colors.text().color().name(),
                 colors.button().color().name(),
                 colors.mid().color().name(),
                 colors.highlight().color().name(),
                 colors.highlightedText().color().name(),
                 colors.buttonText().color().name()));

    for (int row = 0; row < _parameters->topLevelItemCount(); ++row)
    {
        auto* group = _parameters->topLevelItem(row);
        group->setBackground(0, colors.alternateBase());
        for (int child = 0; child < group->childCount(); ++child)
        {
            group->child(child)->setForeground(1, colors.link());
        }
    }
    _select(_parameters->currentItem());
}

void NodeReferenceWidget::setNode(const QJsonObject& node)
{
    if (_node == node)
    {
        return;
    }
    _node = node;
    _title->setText(safe(node.value("title").toString())
                    + " &nbsp; <span style='font-weight:normal;font-size:10pt;font-family:Consolas'>"
                    + safe(node.value("id").toString()) + "</span>");
    _description->setText(node.value("description").toString());
    _description->setVisible(!_description->text().isEmpty());
    _block->setNode(node);
    _compose();
    _parameters->clear();
    QMap<QString, QTreeWidgetItem*> groups;
    const auto                      fields = node.value("fields").toArray();
    for (qsizetype i = 0; i < fields.size(); ++i)
    {
        const auto field = fields[i].toObject();
        auto       group = field.value("group").toString();
        if (group.isEmpty())
        {
            group = tr("Settings");
        }
        if (!groups.contains(group))
        {
            auto* item = new QTreeWidgetItem(_parameters, {group});
            item->setFlags(Qt::ItemIsEnabled);
            auto font = item->font(0);
            font.setBold(true);
            item->setFont(0, font);
            item->setBackground(0, palette().alternateBase());
            item->setFirstColumnSpanned(true);
            item->setExpanded(true);
            groups.insert(group, item);
        }
        auto* item = new QTreeWidgetItem(groups[group],
                                         {field.value("title").toString(field.value("key").toString()),
                                          field.value("defaultLabel").toString(jsonText(field.value("default")))});
        item->setData(0, Qt::UserRole, int(i));
        item->setForeground(1, palette().link());
        item->setToolTip(0, safe(item->text(0)));
        item->setToolTip(1, safe(item->text(1)));
    }
    _parameters->setVisible(!groups.isEmpty());
    if (!groups.isEmpty())
    {
        _parameters->setCurrentItem(_parameters->topLevelItem(0)->child(0));
        _parameters->scrollToTop();
    }
    else
    {
        _details->setPlainText(node.value("error").toString(tr("This node has no configurable parameters.")));
    }
    _scroll->ensureVisible(0, 0);
}

void NodeReferenceWidget::_select(QTreeWidgetItem* item)
{
    if (!item || !item->parent())
    {
        return;
    }
    const auto field  = _node.value("fields").toArray().at(item->data(0, Qt::UserRole).toInt()).toObject();
    const auto accent = palette().color(QPalette::Link).name();
    const auto soft   = palette().color(QPalette::AlternateBase).name();
    QString    html
        = QString(
              "<style>code{color:%1;font-family:Consolas;} pre{background:%2;white-space:pre-wrap;font-family:Consolas;} h2{margin-bottom:4px;} td{padding:5px 2px;}</style>")
              .arg(accent, soft);
    html += "<h2>" + safe(field.value("title").toString()) + "</h2><code>" + safe(field.value("key").toString())
          + "</code>";
    const auto description = field.value("description").toString();
    if (!description.isEmpty())
    {
        html += "<p>" + safe(description) + "</p>";
    }
    html     += "<table width='100%' cellspacing='0'>";
    auto row  = [&](const QString& name, const QString& value) {
        if (!value.isEmpty())
        {
            html += "<tr><td>" + safe(name) + "</td><td align='right'><b>" + safe(value) + "</b></td></tr>";
        }
    };
    row(tr("Type"), field.value("type").toString());
    row(tr("Default"), field.value("default").isNull() ? tr("Not specified") : jsonText(field.value("default")));
    row(tr("Values"), field.value("values").toString());
    row(tr("Available when"), field.value("condition").toString());
    if (field.value("path") != field.value("key"))
    {
        row(tr("Settings path"), field.value("path").toString());
    }
    if (field.value("required").toBool())
    {
        row(tr("Required"), tr("Yes"));
    }
    html += "</table>";
    if (!field.value("yaml").toString().isEmpty())
    {
        html += "<p>YAML example</p><pre>" + safe(field.value("yaml").toString()) + "</pre>";
    }
    const auto
        assets = field.contains("assetOwner") ?
                     _node.value("childAssets").toObject().value(field.value("assetOwner").toString()).toObject() :
                     _node.value("assets").toObject();
    static_cast<ArticleText*>(_details)->setAssets(assets);
    _details->setHtml(html);
    if (!field.value("notes").toString().isEmpty())
    {
        QTextCursor cursor(_details->document());
        cursor.movePosition(QTextCursor::End);
        cursor.insertBlock();
        cursor.insertMarkdown(field.value("notes").toString(), markdownFeatures);
    }
    _details->moveCursor(QTextCursor::Start);
}

void NodeReferenceWidget::findText(const QString& text)
{
    if (text.isEmpty())
    {
        return;
    }
    if (_details->find(text))
    {
        return;
    }
    for (auto* section : _prose)
    {
        if (section->find(text))
        {
            _scroll->ensureWidgetVisible(section);
            return;
        }
    }
    const auto              fields = _node.value("fields").toArray();
    QList<QTreeWidgetItem*> items;
    for (int i = 0; i < _parameters->topLevelItemCount(); ++i)
    {
        auto* group = _parameters->topLevelItem(i);
        for (int j = 0; j < group->childCount(); ++j)
        {
            items.append(group->child(j));
        }
    }
    const auto start = items.indexOf(_parameters->currentItem());
    for (qsizetype offset = 1; offset <= items.size(); ++offset)
    {
        auto*      item  = items[(start + offset) % items.size()];
        const auto field = fields.at(item->data(0, Qt::UserRole).toInt()).toObject();
        for (const auto& key : {"title",
                                "key",
                                "description",
                                "values",
                                "type",
                                "path",
                                "condition",
                                "yaml",
                                "defaultLabel",
                                "group",
                                "notes"})
        {
            if (field.value(key).toString().contains(text, Qt::CaseInsensitive))
            {
                item->parent()->setExpanded(true);
                _parameters->setCurrentItem(item);
                _details->moveCursor(QTextCursor::Start);
                _details->find(text);
                return;
            }
        }
    }
}

void NodeReferenceWidget::setArticleFont(const QFont& font)
{
    setFont(font);
    _parameters->setFont(font);
    _parameters->header()->setFont(font);
    _parameters->setColumnWidth(1, QFontMetrics(font).horizontalAdvance("Standard      "));
    _description->setFont(font);
    _block->setFont(font);
    _details->setFont(font);
    for (auto* section : _prose)
    {
        section->setFont(font);
        static_cast<ArticleText*>(section)->fit();
    }
    auto titleFont = font;
    titleFont.setPointSizeF(qMax(18.0, font.pointSizeF() * 1.65));
    titleFont.setBold(true);
    _title->setFont(titleFont);
    auto heading = font;
    heading.setBold(true);
    heading.setPointSizeF(font.pointSizeF() * 1.25);
    _heading->setFont(heading);
    _details->document()->setDefaultFont(font);
}

void NodeReferenceWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const bool narrow = width() < 540;
    _split->setOrientation(narrow ? Qt::Vertical : Qt::Horizontal);
    _split->setMinimumHeight(narrow ? 520 : 340);
}

void NodeReferenceWidget::_compose()
{
    qDeleteAll(_prose);
    _prose.clear();
    _article->removeWidget(_block);
    _article->removeWidget(_heading);
    _article->removeWidget(_split);
    auto prose = [&](const QString& text, bool markdown = true) {
        if (text.trimmed().isEmpty())
        {
            return;
        }
        auto* section = new ArticleText(_scroll->widget(), true);
        section->setObjectName("helpNodeProse");
        section->setFont(font());
        section->setAssets(_node.value("assets").toObject());
        connect(section, &QTextBrowser::anchorClicked, this, &NodeReferenceWidget::linkRequested, Qt::QueuedConnection);
        if (markdown)
        {
            section->document()->setMarkdown(text, markdownFeatures);
        }
        else
        {
            section->setHtml(text);
        }
        _article->addWidget(section);
        _prose.append(section);
        section->fit();
    };
    if (_node.contains("documentationError"))
    {
        prose(safe(_node.value("documentationError").toString()), false);
    }
    for (const auto& part : NodeDocumentation::sections(_node.value("body").toString()))
    {
        const auto kind = part.toObject().value("kind").toString();
        if (kind == "diagram")
        {
            _article->addWidget(_block);
        }
        else if (kind == "parameters")
        {
            _article->addWidget(_heading);
            _article->addWidget(_split, 1);
        }
        else if (kind == "markdown")
        {
            prose(part.toObject().value("text").toString());
        }
        else if (kind == "inputs" || kind == "outputs")
        {
            const bool input        = kind == "inputs";
            const auto names        = _node.value(kind).toArray();
            const auto descriptions = _node.value(input ? "inputDescriptions" : "outputDescriptions").toObject();
            QString    html         = input ? "<h3>Inputs</h3>" : "<h3>Outputs</h3>";
            for (int i = 0; i < names.size(); ++i)
            {
                const auto name  = names.at(i).toString();
                const auto flow  = names.size() == 2 ? (i == 0 ? "Rx" : "Tx") : (input ? "In" : "Out");
                html            += "<p>" + QString(flow) + " &nbsp; <b>" + safe(name) + "</b> "
                                 + safe(descriptions.value(name).toString()) + "</p>";
            }
            prose(html, false);
        }
        else if (kind == "configuration")
        {
            QStringList lines;
            for (const auto& value : _node.value("fields").toArray())
            {
                const auto field = value.toObject();
                if (field.value("active").toBool() && !field.value("yaml").toString().isEmpty())
                {
                    lines.append(safe(field.value("yaml").toString()));
                }
            }
            if (!lines.isEmpty())
            {
                prose("<h3>Configuration</h3><pre>" + lines.join('\n') + "</pre>", false);
            }
        }
        else if (kind == "related")
        {
            QStringList links;
            const auto  labels = _node.value("relatedLabels").toObject();
            for (const auto& value : _node.value("related").toArray())
            {
                const auto id = value.toString();
                links.append(labels.contains(id) ? "<a href='help:processor." + safe(id) + "'>"
                                                       + safe(labels.value(id).toString()) + "</a>" :
                                                   safe(id));
            }
            if (!links.isEmpty())
            {
                prose("<h3>Related nodes</h3>" + links.join(" &nbsp; &middot; &nbsp; "), false);
            }
        }
    }
    QStringList credits;
    for (const auto& key : {"author", "version"})
    {
        if (!_node.value(key).toString().isEmpty())
        {
            credits.append(safe(_node.value(key).toString()));
        }
    }
    prose(credits.join(" &nbsp; &middot; &nbsp; "), false);
}
