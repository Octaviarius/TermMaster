#include "NodeDiagram.h"

#include <QEvent>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QPainter>
#include <QPainterPath>

NodeDiagram::NodeDiagram(QWidget* parent) : QWidget(parent)
{
    setObjectName("helpNodeBlock");
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void NodeDiagram::setNode(const QJsonObject& node)
{
    _node = node;
    QStringList names;
    names << node.value("title").toString();
    for (const auto& key : {"inputs", "outputs"})
    {
        for (const auto& value : node.value(key).toArray())
        {
            names << value.toString();
        }
    }
    setToolTip(names.join('\n').toHtmlEscaped());
    setAccessibleName(node.value("title").toString());
    setAccessibleDescription(tr("Lineflow node. Inputs: %1. Outputs: %2.")
                                 .arg(node.value("inputs").toArray().toVariantList().isEmpty() ?
                                          tr("none") :
                                          names.mid(1, node.value("inputs").toArray().size()).join(", "),
                                      names.mid(1 + node.value("inputs").toArray().size()).join(", ")));
    updateGeometry();
    update();
}

QSize NodeDiagram::sizeHint() const
{
    return QSize(430, qCeil(QFontMetricsF(font()).height() * 8));
}

QSize NodeDiagram::minimumSizeHint() const
{
    return QSize(80, sizeHint().height());
}

void NodeDiagram::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange)
    {
        updateGeometry();
    }
    update();
}

void NodeDiagram::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QFontMetricsF metrics(font());
    const qreal         line       = metrics.height();
    const qreal         margin     = qMax(6.0, line * .45);
    const qreal         blockWidth = qMax(1.0, qMin(qreal(width()) - margin * 2, 390.0 * line / 17.0));
    const QRectF        block((width() - blockWidth) / 2, line * 2, blockWidth, line * 4);
    const bool          dark = palette().color(QPalette::Base).lightnessF() < .5;
    const QColor        ink(dark ? "#dde8f5" : "#263b52");
    const QColor        accent(dark ? "#8cc9ff" : "#235d99");
    painter.setPen(QPen(QColor("#71869c"), 1));
    painter.setBrush(QColor(dark ? "#243449" : "#edf4fc"));
    painter.drawRoundedRect(block, 6, 6);
    auto text = [&](const QRectF& rect, const QString& value, bool bold = false) {
        auto textFont = font();
        textFont.setBold(bold);
        painter.setFont(textFont);
        painter.setPen(ink);
        painter.drawText(rect,
                         Qt::AlignCenter,
                         QFontMetricsF(textFont).elidedText(value, Qt::ElideRight, qMax(0.0, rect.width() - 8)));
    };
    text(QRectF(block.left() + 4, block.center().y() - line / 2, block.width() - 8, line),
         _node.value("title").toString(),
         true);
    const auto inputs  = _node.value("inputs").toArray();
    const auto outputs = _node.value("outputs").toArray();
    const bool duplex  = inputs.size() == 2 && outputs.size() == 2;
    auto port = [&](int index, int count, const QString& label, bool top, bool downward, const QString& direction) {
        const qreal laneWidth = block.width() / qMax(1, count);
        const qreal x         = block.left() + laneWidth * (index + .5);
        const qreal y         = top ? block.top() : block.bottom();
        const qreal radius    = qMax(2.5, line * .18);
        painter.setPen(QPen(accent, 1.2));
        painter.setBrush(accent);
        painter.drawEllipse(QPointF(x, y), radius, radius);
        const qreal near = top ? y - line * .4 : y + line * .4;
        const qreal far  = top ? y - line * .98 : y + line * .98;
        painter.drawLine(QPointF(x, near), QPointF(x, far));
        const qreal tip  = downward ? qMax(near, far) : qMin(near, far);
        const qreal tail = tip + (downward ? -1 : 1) * line * .25;
        painter.drawLine(QPointF(x, tip), QPointF(x - line * .18, tail));
        painter.drawLine(QPointF(x, tip), QPointF(x + line * .18, tail));
        text(QRectF(x - laneWidth / 2, top ? y + line * .25 : y - line * 1.25, laneWidth, line), label);
        if (!direction.isEmpty())
        {
            text(QRectF(x - laneWidth / 2, top ? y - line * 2 : y + line * 1.1, laneWidth, line), direction);
        }
    };
    if (duplex)
    {
        port(0, 2, inputs[0].toString(), true, true, "Rx");
        port(1, 2, outputs[1].toString(), true, false, "Tx");
        port(0, 2, outputs[0].toString(), false, true, {});
        port(1, 2, inputs[1].toString(), false, false, {});
    }
    else
    {
        for (qsizetype i = 0; i < inputs.size(); ++i)
        {
            port(int(i), int(inputs.size()), inputs[i].toString(), true, true, {});
        }
        for (qsizetype i = 0; i < outputs.size(); ++i)
        {
            port(int(i), int(outputs.size()), outputs[i].toString(), false, true, {});
        }
    }
}
