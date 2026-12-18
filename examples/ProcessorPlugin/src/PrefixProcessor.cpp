#include "PrefixProcessor.h"

#include <QFile>
#include <stdexcept>

void PrefixProcessor::describe(termaster::lineflow::NodeType<PrefixProcessor>& node)
{
    QFile schema(":/ProcessorTutorial/Prefix.yaml");
    if (!schema.open(QIODevice::ReadOnly))
    {
        throw std::runtime_error("Prefix example needs its embedded settings schema");
    }
    node.id("sample.prefix").name("Prefix packet (example)").group("Examples").help("example.prefix");
    node.input("input", &PrefixProcessor::_process).title("Packet").returns(&PrefixProcessor::_output);
    node.output("output", &PrefixProcessor::_output).title("Prefixed packet");
    node.settingsSchema(schema.readAll(),
                        [](PrefixProcessor& object, QVariantMap& configuration, const ::Processor::Limits& limits) {
                            if (!configuration.contains("prefix"))
                            {
                                configuration.insert("prefix", "[sample] ");
                            }
                            const auto prefix = configuration.value("prefix");
                            if (prefix.typeId() != QMetaType::QString || prefix.toString().size() > 256)
                            {
                                throw std::invalid_argument("Prefix must be a string of at most 256 UTF-16 code units");
                            }
                            object._prefix = prefix.toString().toUtf8();
                            if (limits.maxChunks < 1 || limits.maxBytes < object._prefix.size())
                            {
                                throw std::invalid_argument("Processor limits cannot hold one prefix packet");
                            }
                            object._maximumBytes = limits.maxBytes;
                            object.ctx().setInputLimit(limits.maxBytes - object._prefix.size());
                        });
}

QByteArray PrefixProcessor::_process(QByteArray input)
{
    if (input.size() > _maximumBytes - _prefix.size())
    {
        throw std::length_error("Prefixed packet exceeds runtime byte limit");
    }
    QByteArray bytes;
    bytes.reserve(_prefix.size() + input.size());
    bytes.append(_prefix);
    bytes.append(input);
    return bytes;
}
