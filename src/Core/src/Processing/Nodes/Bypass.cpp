#include "Bypass.h"

#include <Termaster/Core/Processing/PacketStorage.h>

void Bypass::describe(termaster::lineflow::NodeType<Bypass>& node, bool duplex)
{
    using termaster::lineflow::Flow;
    node.id(duplex ? "native.duplex-bypass" : "native.bypass")
        .name(duplex ? "Bypass (Duplex)" : "Bypass")
        .group("Control")
        .settingsSchema(schema());
    node.input("incoming", &Bypass::_receive)
        .title(duplex ? "Wire" : "Data")
        .flow(Flow::Rx)
        .returns(&Bypass::_receiveOutput);
    node.output("outgoing", &Bypass::_receiveOutput).title(duplex ? "Bytes" : "Data").flow(Flow::Rx);
    if (duplex)
    {
        node.input("transmit", &Bypass::_transmit).title("Bytes").flow(Flow::Tx).returns(&Bypass::_transmitOutput);
        node.output("wire", &Bypass::_transmitOutput).title("Wire").flow(Flow::Tx);
    }
}
QByteArray Bypass::schema()
{
    return "version: 1\ntype: termaster.settings-schema\ndescription: Bypass processor\ncontent:\n  type: object\n  properties: {}\n";
}
std::unique_ptr<::Processor> Bypass::create(const QVariantMap&         configuration,
                                            const ::Processor::Limits& limits,
                                            QString*                   error)
{
    termaster::lineflow::Registry nodes;
    nodes.add<Bypass>();
    return nodes.types().first().create(configuration, limits, error);
}
QByteArray Bypass::_receive(QByteArray data)
{
    retainPacketBytes(data, "bypass");
    return data;
}
QByteArray Bypass::_transmit(QByteArray data)
{
    retainPacketBytes(data, "bypass");
    return data;
}
