#pragma once

#include <QJsonObject>
#include <Termaster/Core/Processing/ProcessorRegistry.h>

/** Copies node metadata into the help reference without constructing processors. */
class NodeReference
{
public:
    static QJsonObject describe(const ProcessorRegistry::Type& type);
    /** Resolve saved child occurrences and checked inline schemas on the registry thread. */
    static QJsonObject describe(const ProcessorRegistry&       registry,
                                const ProcessorRegistry::Type& type,
                                const QVariantMap&             configuration = {});
};
