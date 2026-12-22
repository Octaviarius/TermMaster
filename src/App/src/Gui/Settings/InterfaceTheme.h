#pragma once

#include <QMap>
#include <QPalette>

/** Immutable interface palettes bundled with the application. */
struct InterfaceTheme
{
    QString         name;
    Qt::ColorScheme scheme;
    QPalette        palette;

    static const QMap<QString, InterfaceTheme>& catalog();
};
