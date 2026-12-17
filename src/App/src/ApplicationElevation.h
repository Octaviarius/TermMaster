#pragma once

#include <QStringList>

/** Process-local elevation state. Never persist consent or reuse a credential. */
class ApplicationElevation final
{
public:
    enum class Level
    {
        Unknown,
        Standard,
        Administrator
    };
    struct Resume
    {
        QString workspace;
        QString terminal;
    };

    static Level       level();
    static QStringList arguments(const Resume& request);
    static Resume      resume(const QStringList& arguments, Level level);
    static bool        relaunch(const Resume& request, QString* error);
};
