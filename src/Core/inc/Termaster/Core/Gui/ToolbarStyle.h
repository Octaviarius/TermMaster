#pragma once

#include <QObject>

class QWidget;

/** Shares checked button colors across toolbars and standalone toolbar controls. */
class ToolbarStyle final : public QObject
{
    Q_OBJECT
public:
    /** Call once after configuring the bar or tool button. Its existing style is preserved. */
    static void install(QWidget* widget);

private:
    explicit ToolbarStyle(QObject* parent);
    bool          eventFilter(QObject* watched, QEvent* event) override;
    Q_SIGNAL void paletteUpdated(const QString& rule);
};
