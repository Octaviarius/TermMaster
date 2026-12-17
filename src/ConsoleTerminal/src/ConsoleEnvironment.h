#pragma once

#include <QProcessEnvironment>
#include <QVariantMap>

/** Read-only environment snapshots and bounded explicit shell overrides. */
class ConsoleEnvironment
{
public:
    static QProcessEnvironment userEnvironment(QString* error = nullptr);
    /** The caller owns the verified primary token for the duration of this read. */
    static QProcessEnvironment environmentForToken(QString* error, void* userToken);
    static QProcessEnvironment apply(const QProcessEnvironment& base,
                                     const QVariantMap&         overrides,
                                     QString*                   error = nullptr);
    static bool                validateOverrides(const QVariantMap& overrides, QString* error = nullptr);
};
