#include "Framer.h"

#include <QList>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace
{
int hexDigit(QChar value)
{
    const auto byte = value.unicode();
    if (byte >= '0' && byte <= '9')
    {
        return byte - '0';
    }
    if (byte >= 'a' && byte <= 'f')
    {
        return byte - 'a' + 10;
    }
    if (byte >= 'A' && byte <= 'F')
    {
        return byte - 'A' + 10;
    }
    return -1;
}

std::optional<QByteArray> decodeEnding(const QString& text, QString* error)
{
    const auto reject = [&](const char* message) -> std::optional<QByteArray> {
        if (error)
        {
            *error = QString::fromLatin1(message);
        }
        return std::nullopt;
    };
    // No valid 256-byte pattern needs more than 1024 escaped UTF-16 units.
    if (text.isEmpty() || text.size() > 1024)
    {
        return reject("Framer ending must decode to 1 to 256 bytes");
    }
    QByteArray result;
    for (qsizetype index = 0; index < text.size();)
    {
        if (text[index] != '\\')
        {
            const auto start = index;
            while (index < text.size() && text[index] != '\\')
            {
                ++index;
            }
            result.append(text.mid(start, index - start).toUtf8());
        }
        else
        {
            if (++index == text.size())
            {
                return reject("Framer ending has an incomplete escape");
            }
            const auto escaped = text[index++];
            if (escaped == 'r')
            {
                result.append('\r');
            }
            else if (escaped == 'n')
            {
                result.append('\n');
            }
            else if (escaped == '0')
            {
                result.append('\0');
            }
            else if (escaped == '\\')
            {
                result.append('\\');
            }
            else if (escaped == 'x')
            {
                if (index + 1 >= text.size())
                {
                    return reject("Framer hexadecimal escape requires two digits");
                }
                const auto high = hexDigit(text[index]);
                const auto low  = hexDigit(text[index + 1]);
                if (high < 0 || low < 0)
                {
                    return reject("Framer ending has an invalid hexadecimal escape");
                }
                result.append(char((high << 4) | low));
                index += 2;
            }
            else
            {
                return reject("Framer ending contains an unsupported escape");
            }
        }
        if (result.size() > 256)
        {
            return reject("Framer ending must decode to 1 to 256 bytes");
        }
    }
    if (result.isEmpty())
    {
        return reject("Framer ending must decode to 1 to 256 bytes");
    }
    return result;
}

} // namespace

QList<QByteArray> Framer::_process(QByteArray input)
{
    QList<QByteArray> outputs;
    qsizetype         outputBytes = 0;
    QString           error;
    const auto        fail  = [&](const char* message) { error = QString::fromLatin1(message); };
    const auto        frame = [&](bool delimiter) {
        auto bytes = std::move(_buffer);
        _buffer.clear();
        _matched = 0;
        if (delimiter && !_includeEnding)
        {
            bytes.chop(_ending.size());
        }
        if (bytes.isEmpty() && !_emitEmpty)
        {
            return;
        }
        if (outputs.size() >= _limits.maxChunks || bytes.size() > _limits.maxBytes - outputBytes)
        {
            fail("Framer output exceeds runtime queue limits");
            return;
        }
        outputBytes += bytes.size();
        outputs.append(std::move(bytes));
    };
    for (const char byte : input)
    {
        // Count buffered raw bytes, including an incomplete delimiter, before allocation.
        if (_buffer.size() >= _limits.maxBytes - outputBytes)
        {
            fail("Framer accumulated frame exceeds its byte limit");
            break;
        }
        _buffer.append(byte);
        while (_matched > 0 && byte != _ending[_matched])
        {
            _matched = _prefix[size_t(_matched - 1)];
        }
        if (byte == _ending[_matched])
        {
            ++_matched;
        }
        const bool delimiter = _matched == _ending.size();
        const bool sized     = _frameSize > 0 && _buffer.size() == _frameSize;
        if (delimiter || sized)
        {
            // A complete delimiter wins a tie with the raw-size rule.
            frame(delimiter);
            if (!error.isEmpty())
            {
                break;
            }
        }
    }
    if (!error.isEmpty())
    {
        _buffer.clear();
        _matched = 0;
        throw std::runtime_error(error.toStdString());
    }
    return outputs;
}

void Framer::stop()
{
    _buffer.clear();
    _matched = 0;
}

QByteArray Framer::schema()
{
    return R"(version: 1
type: termaster.settings-schema
description: Stateful byte framing settings
content:
  type: object
  x-groups:
    - {id: framing, title: Framing, order: 0}
  properties:
    frameSize:
      x-documentation: Size and delimiter triggers share the buffer. A zero size leaves delimiter framing active; incomplete bytes remain buffered until a trigger or cancellation.
      type: integer
      minimum: 0
      maximum: 2147483647
      default: 0
      title: Frame size in bytes
      description: Zero disables size-triggered emission; runtime byte limits remain active.
      x-group: framing
      x-order: 1
    ending:
      x-documentation: Matches may span incoming packet boundaries. This setting specifies bytes rather than a regular expression.
      type: string
      default: '\r'
      maxLength: 1024
      title: Ending byte pattern
      description: 'Escapes: \r, \n, \0, \xHH and \\; other text uses UTF-8.'
      x-group: framing
      x-order: 2
    includeEnding:
      type: boolean
      default: false
      title: Include matched ending
      description: Retain delimiter bytes at the end of emitted delimiter-terminated frames.
      x-group: framing
      x-order: 3
    emitEmpty:
      type: boolean
      default: true
      title: Emit empty frames
      description: Emit an empty packet when a delimiter occurs without preceding payload.
      x-group: framing
      x-order: 4
)";
}

void Framer::describe(termaster::lineflow::NodeType<Framer>& node)
{
    node.description(QStringLiteral("Split a stream by delimiters or fixed size."))
        .documentation(QStringLiteral(R"DOC(## Usage

Accumulate stream chunks and emit complete frames through output. Configure a delimiter or fixed frame size.

## Example

With ending set to \r and includeEnding false, input `41 0D 42 0D` emits `41` and `42`.

## Limitations and failures

Incomplete trailing frames remain buffered. Frame accumulation and output are bounded by runtime limits.
)DOC"))
        .related({QStringLiteral("native.timed-framer")});

    node.id("native.framer").name("Delimiter Framer").group("Framing").failStop();
    node.input("input", &Framer::_process).title("Stream").returns(&Framer::_output);
    node.output("output", &Framer::_output).title("Frames");
    node.settingsSchema(schema(), &Framer::_configure);
}

void Framer::_configure(QVariantMap& resolved, const ::Processor::Limits& limits)
{
    if (limits.maxSteps <= 0)
    {
        throw std::invalid_argument("Framer runtime step limit must be positive");
    }

    const QVariantMap defaults {
        {    "frameSize",     0},
        {       "ending", "\\r"},
        {"includeEnding", false},
        {    "emitEmpty",  true}
    };
    for (auto it = defaults.cbegin(); it != defaults.cend(); ++it)
    {
        if (!resolved.contains(it.key()))
        {
            resolved.insert(it.key(), it.value());
        }
    }
    for (const auto& key : {"includeEnding", "emitEmpty"})
    {
        if (resolved.value(key).typeId() != QMetaType::Bool)
        {
            throw std::invalid_argument("Framer flags must be boolean values");
        }
    }
    const auto integer = [&](const char* key) -> std::optional<qsizetype> {
        const auto value = resolved.value(key);
        const auto type  = value.typeId();
        if (type != QMetaType::Int && type != QMetaType::UInt && type != QMetaType::LongLong
            && type != QMetaType::ULongLong && type != QMetaType::Double)
        {
            return std::nullopt;
        }
        const auto number = value.toDouble();
        if (!std::isfinite(number) || number < 0 || number > 2147483647.0 || number != std::floor(number))
        {
            return std::nullopt;
        }
        return qsizetype(number);
    };
    const auto size = integer("frameSize");
    if (!size)
    {
        throw std::invalid_argument("Framer frame size must be an integer from 0 to 2147483647");
    }
    if (resolved.value("ending").typeId() != QMetaType::QString)
    {
        throw std::invalid_argument("Framer ending must be text");
    }
    QString    error;
    const auto ending = decodeEnding(resolved.value("ending").toString(), &error);
    if (!ending)
    {
        throw std::invalid_argument(error.toStdString());
    }
    _limits        = limits;
    _ending        = *ending;
    _frameSize     = *size;
    _includeEnding = resolved.value("includeEnding").toBool();
    _emitEmpty     = resolved.value("emitEmpty").toBool();
    _prefix.resize(size_t(_ending.size()));
    qsizetype matched = 0;
    for (qsizetype index = 1; index < _ending.size(); ++index)
    {
        while (matched > 0 && _ending[index] != _ending[matched])
        {
            matched = _prefix[size_t(matched - 1)];
        }
        if (_ending[index] == _ending[matched])
        {
            ++matched;
        }
        _prefix[size_t(index)] = matched;
    }
}

std::unique_ptr<::Processor> Framer::create(const QVariantMap&         configuration,
                                            const ::Processor::Limits& limits,
                                            QString*                   error)
{
    termaster::lineflow::Registry registry;
    registry.add<Framer>();
    return registry.types().first().create(configuration, limits, error);
}
