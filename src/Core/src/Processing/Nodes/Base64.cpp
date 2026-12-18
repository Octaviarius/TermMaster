#include "Base64.h"

#include "Base64Decoder.h"
#include "Base64Encoder.h"

namespace
{
QByteArray envelope(const QByteArray& properties)
{
    return "version: 1\ntype: termaster.settings-schema\ndescription: Base64 processor settings\ncontent:\n  type: object\n  x-groups:\n    - {id: format, title: Format, order: -1}\n  properties:\n"
         + properties;
}
} // namespace

Codec::Definition Base64::descriptor()
{
    return {
        envelope(
            "    alphabet: {type: string, title: Alphabet, description: Choose Standard for + and / or URL for - and _., enum: [standard, url], x-widget-options: {variantTitles: {standard: Standard, url: URL}}, default: standard, x-group: format}\n"),
        R"(padding: {type: boolean, title: Emit padding, description: Append = characters to complete the final group of four., default: true}
lineLength: {type: integer, title: Line length, description: Wrap encoded text after this many characters. Zero disables wrapping. Use a multiple of four., minimum: 0, maximum: 4096, multipleOf: 4, default: 0}
lineEnding: {type: string, title: Line ending, description: Separate wrapped lines with LF or CRLF. Used only when line length is greater than zero., enum: [lf, crlf], x-widget-options: {variantTitles: {lf: LF, crlf: CRLF}}, default: lf}
)",
        R"(ignoreWhitespace: {type: boolean, title: Ignore ASCII whitespace, description: Skip spaces and ASCII line breaks in received text., default: true}
requirePadding: {type: boolean, title: Require padding, description: Require trailing = characters when the final group is incomplete., default: true}
)",
        Base64Encoder::create,
        Base64Decoder::create,
        "Base64",
        "Bytes"};
}

void Base64::addNodes(termaster::lineflow::Registry& registry)
{
    descriptor().addNodes(registry,
                          "Codecs",
                          {"base64-encoder", "Base64 Encoder"},
                          {"base64-decoder", "Base64 Decoder"},
                          {"base64-codec", "Base64 Codec"});
}
