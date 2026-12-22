#pragma once

#include <QMap>
#include <QPalette>

/** Interface palettes read from the themes directory at startup. */
struct InterfaceTheme
{
    QString         name;
    Qt::ColorScheme scheme;
    QPalette        palette;

    static QMap<QString, InterfaceTheme>        loadDirectory(const QString& path);
    static const QMap<QString, InterfaceTheme>& catalog();
};
