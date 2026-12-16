#pragma once

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPalette>
#include <Termaster/Core/CommandRegistry.h>

/** Render the commands actually registered in this fixture. Use IDs only, never recent paths. */
inline bool saveCommandIcons(const CommandRegistry& registry, const QDir& directory, const QString& suffix, qreal scale)
{
    QList<Command*> rows;
    QJsonArray      commands;
    for (auto* command : registry.commands())
    {
        const auto icon = command->icon();
        commands.append(QJsonObject {
            {  "id", command->name()},
            {"icon",  !icon.isNull()}
        });
        if (!icon.isNull())
        {
            rows.append(command);
        }
    }
    if (rows.isEmpty())
    {
        return false;
    }
    QFile      file(directory.filePath("Commands.json"));
    const auto json = QJsonDocument(commands).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.flush())
    {
        return false;
    }

    const auto palette = QApplication::palette();
    const int  height  = 32;
    const int  width   = 406;
    const int  count   = (rows.size() + 1) / 2;
    QImage     sheet(QSize(width * 2, (count + 1) * height) * scale, QImage::Format_ARGB32_Premultiplied);
    sheet.setDevicePixelRatio(scale);
    sheet.fill(palette.color(QPalette::Window));
    QPainter painter(&sheet);
    painter.setPen(palette.color(QPalette::WindowText));
    for (int col = 0; col < 2; ++col)
    {
        const int x = col * width;
        painter.drawText(QRect(x + 10, 0, width - 10, height), Qt::AlignVCenter, "Command ID");
        for (int i = 0; i < 4; ++i)
        {
            const QStringList labels = {"16", "24", "Off", "Sel"};
            painter.drawText(QRect(x + width - 128 + i * 32, 0, 32, height), Qt::AlignCenter, labels[i]);
        }
    }
    for (int row = 0; row < rows.size(); ++row)
    {
        const auto* command = rows[row];
        const int   x       = (row / count) * width;
        const int   y       = (row % count + 1) * height;
        if (painter.fontMetrics().horizontalAdvance(command->name()) > width - 140)
        {
            return false;
        }
        painter.drawText(QRect(x + 10, y, width - 140, height), Qt::AlignVCenter, command->name());
        for (int i = 0; i < 4; ++i)
        {
            const auto mode   = i == 2 ? QIcon::Disabled : i == 3 ? QIcon::Selected : QIcon::Normal;
            const int  size   = i == 0 ? 16 : 24;
            const auto pixmap = command->icon().pixmap(QSize(size, size), scale, mode);
            if (pixmap.isNull())
            {
                return false;
            }
            const QRect cell(x + width - 128 + i * 32, y, 32, height);
            if (i == 3)
            {
                painter.fillRect(cell, palette.highlight());
            }
            painter.drawPixmap(cell.topLeft() + QPoint((32 - size) / 2, (32 - size) / 2), pixmap);
        }
    }
    painter.end();
    return sheet.save(directory.filePath("Commands" + suffix));
}
