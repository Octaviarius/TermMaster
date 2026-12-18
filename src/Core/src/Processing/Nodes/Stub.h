#pragma once
#include <Termaster/Lineflow.h>

/** Discards all input, including empty packets, while completing each invocation. */
class Stub final : public termaster::lineflow::Processor
{
public:
    static void       describe(termaster::lineflow::NodeType<Stub>& node);
    static QByteArray schema();

private:
    termaster::lineflow::Output _output;
    void                        _process(QByteArray data);
};
