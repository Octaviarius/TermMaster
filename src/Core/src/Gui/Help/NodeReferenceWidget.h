#pragma once
#include <QJsonObject>
#include <QWidget>
class QLabel;
class NodeDiagram;
class QVBoxLayout;
class QSplitter;
class QTreeWidget;
class QTreeWidgetItem;
class QTextBrowser;
class QScrollArea;
class NodeReferenceWidget final : public QWidget
{
    Q_OBJECT
public:
    explicit NodeReferenceWidget(QWidget* parent = nullptr);
    void setNode(const QJsonObject& node);
    void findText(const QString& text);
    void setArticleFont(const QFont& font);

signals:
    void linkRequested(const QUrl& url);

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    QJsonObject          _node;
    QVBoxLayout*         _article;
    QList<QTextBrowser*> _prose;
    QLabel*              _title;
    QLabel*              _description;
    NodeDiagram*         _block;
    QSplitter*           _split;
    QLabel*              _heading;
    QTreeWidget*         _parameters;
    QTextBrowser*        _details;
    QScrollArea*         _scroll;
    void                 _applyPalette();
    void                 _compose();
    void                 _select(QTreeWidgetItem* item);
};
