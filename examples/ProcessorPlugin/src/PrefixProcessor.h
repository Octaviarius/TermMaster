#pragma once

#include <Termaster/Lineflow.h>

/** Complete-packet UTF-8 prefix example using the native authoring SDK. */
class PrefixProcessor final : public termaster::lineflow::Processor
{
public:
    static void describe(termaster::lineflow::NodeType<PrefixProcessor>& node);

private:
    termaster::lineflow::Output _output;
    QByteArray                  _prefix;
    qsizetype                   _maximumBytes = 0;

    QByteArray _process(QByteArray input);
};
