#pragma once
#include <QJsonObject>
#include <QWidget>

/** Font-scaled, presentation-only Lineflow topology diagram. */
class NodeDiagram final : public QWidget
{
public:
    explicit NodeDiagram(QWidget* parent = nullptr);
    void  setNode(const QJsonObject& node);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    QJsonObject _node;
};
