#include "InterfaceTheme.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <Termaster/Core/SettingsSchema.h>
#include <stdexcept>

namespace
{
InterfaceTheme loadTheme(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        throw std::runtime_error(file.errorString().toStdString());
    }
    constexpr int maxBytes = 64 * 1024;
    const auto    bytes    = file.read(maxBytes + 1);
    if (bytes.size() > maxBytes || file.error() != QFileDevice::NoError)
    {
        throw std::runtime_error("Unreadable theme or file exceeds 64 KiB");
    }
    const auto document = SettingsSchema::parseValue(bytes).toMap();
    const auto content  = document.value("content").toMap();
    const auto name     = content.value("name").toString();
    const auto scheme   = content.value("scheme").toString();
    if (document.value("version").toInt() != 1 || document.value("type") != "termaster.theme"
        || name.trimmed().isEmpty() || name.size() > 100 || (scheme != "light" && scheme != "dark"))
    {
        throw std::runtime_error(("Invalid interface theme: " + path).toStdString());
    }

    const auto colors = content.value("colors").toMap();
    const auto color  = [&](const QString& key) {
        const QColor value(colors.value(key).toString());
        if (!value.isValid() || value.alpha() != 255)
        {
            throw std::runtime_error(("Invalid theme color " + key + " in " + path).toStdString());
        }
        return value;
    };
    const auto window = color("window");
    const auto base   = color("base");
    const auto button = color("button");
    const auto text   = color("text");
    const auto accent = color("accent");
    const auto border = color("border");
    const auto mix    = [](QColor a, QColor b, int percent) {
        const auto channel = [percent](int x, int y) { return (x * (100 - percent) + y * percent) / 100; };
        return QColor(channel(a.red(), b.red()), channel(a.green(), b.green()), channel(a.blue(), b.blue()));
    };

    QPalette palette;
    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, window);
    palette.setColor(QPalette::Button, button);
    palette.setColor(QPalette::ToolTipBase, button);
    palette.setColor(QPalette::Accent, accent);
    palette.setColor(QPalette::Link, color("link"));
    palette.setColor(QPalette::LinkVisited, mix(accent, text, 40));
    palette.setColor(QPalette::Highlight, mix(base, accent, 24));
    palette.setColor(QPalette::PlaceholderText, mix(base, text, 68));
    palette.setColor(QPalette::Light, button.lighter(115));
    palette.setColor(QPalette::Midlight, button.lighter(106));
    palette.setColor(QPalette::Mid, border);
    palette.setColor(QPalette::Dark, border.darker(115));
    palette.setColor(QPalette::Shadow, border.darker(150));
    palette.setColor(QPalette::BrightText, text);
    for (const auto role :
         {QPalette::Text, QPalette::WindowText, QPalette::ButtonText, QPalette::ToolTipText, QPalette::HighlightedText})
    {
        palette.setColor(role, text);
        palette.setColor(QPalette::Disabled, role, mix(window, text, 55));
    }

    return {name, scheme == "dark" ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light, palette};
}
} // namespace

QMap<QString, InterfaceTheme> InterfaceTheme::loadDirectory(const QString& path)
{
    QMap<QString, InterfaceTheme> result;
    const QDir                    directory(path);
    for (const auto& file : directory.entryInfoList({"*.yaml"}, QDir::Files | QDir::NoSymLinks))
    {
        const auto id = file.completeBaseName();
        if (id.isEmpty() || id == "system" || id == "light" || id == "dark")
        {
            qWarning() << "Reserved or empty theme ID:" << file.fileName();
            continue;
        }
        try
        {
            result.insert(id, loadTheme(file.filePath()));
        }
        catch (const std::exception& error)
        {
            qWarning() << "Skipping interface theme" << file.fileName() << error.what();
        }
    }
    return result;
}

const QMap<QString, InterfaceTheme>& InterfaceTheme::catalog()
{
    static const auto themes = loadDirectory(QCoreApplication::applicationDirPath() + "/themes");
    return themes;
}
