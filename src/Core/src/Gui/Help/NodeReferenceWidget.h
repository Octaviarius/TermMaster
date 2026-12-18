#pragma once
#include <QJsonObject>
#include <QWidget>
class QLabel;
class NodeDiagram;
class QSplitter;
class QTreeWidget;
class QTreeWidgetItem;
class QTextBrowser;
class QScrollArea;
class NodeReferenceWidget final : public QWidget
{
public:
    explicit NodeReferenceWidget(QWidget* parent = nullptr);
    void setNode(const QJsonObject& node);
    void findText(const QString& text);
    void setArticleFont(const QFont& font);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    QJsonObject   _node;
    QLabel*       _title;
    QLabel*       _description;
    NodeDiagram*  _block;
    QSplitter*    _split;
    QLabel*       _heading;
    QTreeWidget*  _parameters;
    QTextBrowser* _details;
    QScrollArea*  _scroll;
    void          _select(QTreeWidgetItem* item);
};
