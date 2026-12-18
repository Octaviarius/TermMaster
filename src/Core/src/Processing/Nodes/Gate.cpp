#include "Gate.h"

namespace lf = termaster::lineflow;

QByteArray Gate::schema()
{
    return R"(version: 1
type: termaster.settings-schema
description: Traffic gate settings
content:
  type: object
  properties:
    enabled:
      type: boolean
      title: Enabled
      description: Pass bytes unchanged when enabled; discard input when disabled.
      default: true
      x-group: traffic
  x-groups:
    - id: traffic
      title: Traffic
)";
}

void Gate::describe(lf::NodeType<Gate>& node)
{
    node.description(QStringLiteral("Enable or discard packet traffic."))
        .documentation(QStringLiteral(R"DOC(## Usage

Enable the gate to forward input to output; disable it to discard packets.

## Example

With enabled true, `41 00` produces `41 00`; with false it produces no packet.

## Limitations and failures

Discarded packets cannot be recovered. The enabled setting must be boolean.
)DOC"))
        .related({QStringLiteral("native.bypass")});

    node.id("native.gate").name("Gate").group("Control");
    node.input("input", &Gate::_process).title("Data").returns(&Gate::_output);
    node.output("output", &Gate::_output).title("Data");
    node.settingsSchema(schema(), [](Gate& object, QVariantMap& configuration, const ::Processor::Limits&) {
        const auto enabled = configuration.value("enabled", true);
        if (enabled.typeId() != QMetaType::Bool)
        {
            throw std::invalid_argument("Gate requires a boolean enabled setting");
        }
        object._enabled = enabled.toBool();
        configuration.insert("enabled", object._enabled);
    });
}

std::unique_ptr<::Processor> Gate::create(const QVariantMap&         configuration,
                                          const ::Processor::Limits& limits,
                                          QString*                   error)
{
    lf::Registry registry;
    registry.add<Gate>();
    return registry.types().first().create(configuration, limits, error);
}

std::optional<QByteArray> Gate::_process(QByteArray input)
{
    if (!_enabled)
    {
        return std::nullopt;
    }
    return input;
}
