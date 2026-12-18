#include "Hex.h"

#include "HexDecoder.h"
#include "HexEncoder.h"

namespace
{
QByteArray envelope(const QByteArray& properties)
{
    return "version: 1\ntype: termaster.settings-schema\ndescription: Hex processor settings\ncontent:\n  type: object\n  properties:\n"
         + properties;
}
} // namespace

Codec::Definition Hex::descriptor()
{
    return {
        envelope({}),
        R"(letterCase: {type: string, title: Letter case, description: 'Choose uppercase or lowercase hexadecimal digits.', enum: [upper, lower], x-widget-options: {variantTitles: {upper: Uppercase, lower: Lowercase}}, default: upper}
separator: {x-documentation: 'Decoder whitespace skipping does not make arbitrary separators valid hexadecimal input.', type: string, title: Byte separator, maxLength: 16, default: ' ', description: 'Literal UTF-8 separator, at most 16 characters.'}
)",
        R"(ignoreWhitespace: {type: boolean, title: Ignore ASCII whitespace, description: 'Skip ASCII whitespace before parsing hexadecimal digits.', default: true}
accumulate: {x-documentation: 'When enabled, decoder state spans packets and an odd final digit can delay output. Disabled mode rejects incomplete bytes.', type: boolean, title: Accumulate incomplete HEX byte, description: 'Retain a final unmatched digit until the next incoming packet.', default: false}
)",
        HexEncoder::create,
        HexDecoder::create,
        "HEX",
        "Bytes"};
}

void Hex::addNodes(termaster::lineflow::Registry& registry)
{
    descriptor().addNodes(registry,
                          "Codecs",
                          {"hex-encoder", "HEX Encoder"},
                          {"hex-decoder", "HEX Decoder"},
                          {"hex-codec", "HEX Codec"});
}
