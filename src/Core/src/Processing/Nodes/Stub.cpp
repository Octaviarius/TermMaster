#include "Stub.h"

void Stub::describe(termaster::lineflow::NodeType<Stub>& node)
{
    node.description(QStringLiteral("Terminate a processing lane without output."))
        .documentation(QStringLiteral(R"DOC(## Usage

Connect a lane that should intentionally discard all incoming data.

## Example

Input `41 00` produces no output packet.

## Limitations and failures

This is a sink, with no transport delivery or storage.
)DOC"))
        .related({QStringLiteral("native.gate")});

    node.id("native.stub").name("Stub").group("Control").settingsSchema(schema());
    node.input("incoming", &Stub::_process).title("Data");
    node.output("outgoing", &Stub::_output).title("Data");
}
QByteArray Stub::schema()
{
    return "version: 1\ntype: termaster.settings-schema\ndescription: Stub processor\ncontent:\n  type: object\n  properties: {}\n";
}
void Stub::_process(QByteArray data)
{
    Q_UNUSED(data)
}
