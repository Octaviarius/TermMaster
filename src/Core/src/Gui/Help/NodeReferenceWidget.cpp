#include "NodeReferenceWidget.h"

#include "NodeDiagram.h"

#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QScrollArea>
#include <QSplitter>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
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
    auto* page    = new QWidget;
    auto* article = new QVBoxLayout(page);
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
    _details = new QTextBrowser(_split);
    _details->document()->setDocumentMargin(16);
    _details->setObjectName("helpNodeDetails");
    _details->setOpenLinks(false);
    _split->setChildrenCollapsible(false);
    _split->setSizes({320, 420});
    _split->setMinimumHeight(340);
    article->addWidget(_split, 1);
    _scroll->setWidget(page);
    layout->addWidget(_scroll);
    const bool dark  = palette().color(QPalette::Base).lightnessF() < .5;
    const auto paper = dark ? "#18212d" : "#ffffff";
    const auto ink   = dark ? "#dde8f5" : "#263b52";
    const auto soft  = dark ? "#243449" : "#edf4fc";
    page->setStyleSheet(
        QString(
            "QWidget { background:%1; color:%2; } QTreeWidget::item { padding:6px 3px; } QTreeWidget::item:selected { background:%3; color:%2; } QHeaderView::section {background:%3; padding:6px; border:none; } QTreeWidget,QTextBrowser {border:1px solid %4;}")
            .arg(paper, ink, soft, dark ? "#37485d" : "#d6e2ef"));
    connect(_parameters, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item) { _select(item); });
    setArticleFont(font());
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
            item->setBackground(0, QColor(palette().color(QPalette::Base).lightnessF() < 0.5 ? "#233042" : "#f4f6f9"));
            item->setFirstColumnSpanned(true);
            item->setExpanded(true);
            groups.insert(group, item);
        }
        auto* item = new QTreeWidgetItem(groups[group],
                                         {field.value("title").toString(field.value("key").toString()),
                                          field.value("defaultLabel").toString(jsonText(field.value("default")))});
        item->setData(0, Qt::UserRole, int(i));
        item->setForeground(1, QColor(palette().color(QPalette::Base).lightnessF() < 0.5 ? "#8cc9ff" : "#095da2"));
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
    const bool dark   = palette().color(QPalette::Base).lightnessF() < 0.5;
    const auto accent = dark ? "#8cc9ff" : "#095da2";
    const auto soft   = dark ? "#243449" : "#edf4fc";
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
    _details->setHtml(html);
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
        for (const auto& key :
             {"title", "key", "description", "values", "type", "path", "condition", "yaml", "defaultLabel", "group"})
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
