#pragma once
#include <Termaster/Lineflow.h>

/** Passes bytes and packet boundaries unchanged without configurable behavior. */
class Bypass final : public termaster::lineflow::Processor
{
public:
    static void                         describe(termaster::lineflow::NodeType<Bypass>& node, bool duplex = false);
    static QByteArray                   schema();
    static std::unique_ptr<::Processor> create(const QVariantMap&         configuration,
                                               const ::Processor::Limits& limits,
                                               QString*                   error = nullptr);

private:
    termaster::lineflow::Output _receiveOutput;
    termaster::lineflow::Output _transmitOutput;
    QByteArray                  _receive(QByteArray data);
    QByteArray                  _transmit(QByteArray data);
};
