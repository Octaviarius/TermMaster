#include "ApplicationElevation.h"

#include <QCoreApplication>
#include <QDir>
#include <QUuid>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <shellapi.h>
#endif

ApplicationElevation::Level ApplicationElevation::level()
{
#ifdef Q_OS_WIN
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
    {
        return Level::Unknown;
    }
    TOKEN_ELEVATION info {};
    DWORD           size = 0;
    const auto      ok   = GetTokenInformation(token, TokenElevation, &info, sizeof(info), &size);
    CloseHandle(token);
    if (!ok)
    {
        return Level::Unknown;
    }
    return info.TokenIsElevated ? Level::Administrator : Level::Standard;
#else
    return Level::Standard;
#endif
}

QStringList ApplicationElevation::arguments(const Resume& request)
{
    if (!QDir::isAbsolutePath(request.workspace) || request.workspace.contains(QChar::Null)
        || QUuid(request.terminal).isNull())
    {
        return {};
    }
    return {"--resume-console",
            QString::fromLatin1(request.workspace.toUtf8().toBase64(QByteArray::Base64UrlEncoding)),
            QUuid(request.terminal).toString(QUuid::WithoutBraces)};
}

ApplicationElevation::Resume ApplicationElevation::resume(const QStringList& args, Level current)
{
    if (current != Level::Administrator || args.size() != 4 || args.at(1) != "--resume-console")
    {
        return {};
    }
    const auto path = QByteArray::fromBase64(args.at(2).toLatin1(),
                                             QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    Resume     request {QString::fromUtf8(path), args.at(3)};
    return arguments(request) == args.mid(1) ? request : Resume {};
}

bool ApplicationElevation::relaunch(const Resume& request, QString* error)
{
#ifdef Q_OS_WIN
    const auto args = arguments(request);
    if (!args.isEmpty() && level() == Level::Standard)
    {
        const auto        executable = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
        const auto        parameters = args.join(' ').toStdWString();
        SHELLEXECUTEINFOW launch {};
        launch.cbSize       = sizeof(launch);
        launch.fMask        = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
        launch.lpVerb       = L"runas";
        launch.lpFile       = executable.c_str();
        launch.lpParameters = parameters.c_str();
        launch.nShow        = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&launch))
        {
            const auto code = GetLastError();
            if (error)
            {
                *error = code == ERROR_CANCELLED ?
                             QStringLiteral("Administrator approval was cancelled.") :
                             QStringLiteral("Cannot restart Termaster as administrator (Windows error %1).").arg(code);
            }
            return false;
        }
        if (launch.hProcess)
        {
            CloseHandle(launch.hProcess);
            return true;
        }
    }
#else
    Q_UNUSED(request)
#endif
    if (error)
    {
        *error = QStringLiteral("Cannot establish a Windows administrator session.");
    }
    return false;
}
