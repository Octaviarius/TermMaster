#include <QApplication>
#include <QEvent>
#include <QPalette>
#include <QWidget>
#include <Termaster/Core/Gui/ToolbarStyle.h>

namespace
{
QString buttonRules()
{
    const auto colors = QApplication::palette();
    const auto accent = colors.color(QPalette::Accent);
    const auto base   = colors.color(QPalette::Base);
    // Native Highlight can be saturated. Keep ButtonText legible on checked buttons.
    const QColor fill((76 * base.red() + 24 * accent.red()) / 100,
                      (76 * base.green() + 24 * accent.green()) / 100,
                      (76 * base.blue() + 24 * accent.blue()) / 100);
    return QString(
               " QToolButton:enabled { color: %3; } QToolButton:checked { background: %1; border: 1px solid %2; border-radius: 4px; }")
        .arg(fill.name(), accent.name(), colors.color(QPalette::ButtonText).name());
}
} // namespace

ToolbarStyle::ToolbarStyle(QObject* parent) : QObject(parent)
{
    parent->installEventFilter(this);
}

void ToolbarStyle::install(QWidget* widget)
{
    auto* style = qApp->findChild<ToolbarStyle*>(Qt::FindDirectChildrenOnly);
    if (!style)
    {
        style = new ToolbarStyle(qApp);
    }
    const auto apply = [widget, base = widget->styleSheet()](const QString& rule) {
        const auto sheet = base + rule;
        if (widget->styleSheet() != sheet)
        {
            widget->setStyleSheet(sheet);
        }
    };
    connect(style, &ToolbarStyle::paletteUpdated, widget, apply);
    apply(buttonRules());
}

bool ToolbarStyle::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == qApp && event->type() == QEvent::ApplicationPaletteChange)
    {
        emit paletteUpdated(buttonRules());
    }
    return false;
}
