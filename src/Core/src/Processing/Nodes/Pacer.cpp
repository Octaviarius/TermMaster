#include "Pacer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>

namespace
{
constexpr qint64 secondNs = 1000000000;

qint64 boundedNs(long double value)
{
    return qint64(std::min(value, static_cast<long double>(std::numeric_limits<qint64>::max() / 2)));
}

int hexDigit(QChar value)
{
    const auto code = value.unicode();
    if (code >= '0' && code <= '9')
    {
        return code - '0';
    }
    if (code >= 'a' && code <= 'f')
    {
        return code - 'a' + 10;
    }
    if (code >= 'A' && code <= 'F')
    {
        return code - 'A' + 10;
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
        return {};
    };
    if (text.isEmpty() || text.size() > 1024)
    {
        return reject("Pacer ending must decode to 1 to 256 bytes");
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
                return reject("Pacer ending has an incomplete escape");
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
                    return reject("Pacer hexadecimal escape requires two digits");
                }
                const auto high = hexDigit(text[index]);
                const auto low  = hexDigit(text[index + 1]);
                if (high < 0 || low < 0)
                {
                    return reject("Pacer ending has an invalid hexadecimal escape");
                }
                result.append(char((high << 4) | low));
                index += 2;
            }
            else
            {
                return reject("Pacer ending contains an unsupported escape");
            }
        }
        if (result.size() > 256)
        {
            return reject("Pacer ending must decode to 1 to 256 bytes");
        }
    }
    return result;
}
} // namespace

Pacer::Fragment Pacer::_nextFragment(const QByteArray& bytes, qsizetype offset, qsizetype matched) const
{
    Fragment fragment;
    fragment.matched     = matched;
    const auto remaining = bytes.size() - offset;
    const auto maximum   = _byteDelayNs > 0 ? std::min(qsizetype(1), remaining) :
                           _rate > 0        ? std::min(_burst, remaining) :
                                              remaining;
    if (_lineDelayNs == 0)
    {
        fragment.length  = maximum;
        fragment.matched = matched;
        return fragment;
    }

    for (; fragment.length < maximum;)
    {
        const auto byte = bytes[offset + fragment.length++];
        while (fragment.matched > 0 && byte != _ending[fragment.matched])
        {
            fragment.matched = _prefix[size_t(fragment.matched - 1)];
        }
        if (byte == _ending[fragment.matched])
        {
            ++fragment.matched;
        }
        if (fragment.matched == _ending.size())
        {
            ++fragment.endings;
            fragment.matched = 0;
            break;
        }
    }
    return fragment;
}

termaster::lineflow::Task<void> Pacer::_process(QByteArray input)
{
    qsizetype offset = 0;
    int       events = 0;
    do
    {
        auto       now             = ctx().elapsedNs();
        const auto fragment        = _nextFragment(input, offset, _matched);
        auto       readyNs         = _timingReadyNs;
        auto       plannedFinishNs = _rateFinishNs;
        if (_rate > 0 && fragment.length > 0)
        {
            const auto duration    = std::ceil(static_cast<long double>(fragment.length) * secondNs / _rate);
            plannedFinishNs        = boundedNs(std::max(_rateFinishNs, now) + duration);
            const auto burstWindow = boundedNs(std::ceil(static_cast<long double>(_burst) * secondNs / _rate));
            readyNs                = std::max(readyNs, plannedFinishNs - burstWindow);
        }
        while (readyNs > now)
        {
            const auto waitMs = std::min(qint64(std::numeric_limits<int>::max()), (readyNs - now + 999999) / 1000000);
            co_await termaster::lineflow::sleep(std::chrono::milliseconds(waitMs));
            now = ctx().elapsedNs();
        }
        QByteArray output(input.constData() + offset, fragment.length);
        offset               += fragment.length;
        _matched              = fragment.matched;
        _rateFinishNs         = plannedFinishNs;
        const auto linePause  = boundedNs(static_cast<long double>(_lineDelayNs) * fragment.endings);
        _timingReadyNs        = boundedNs(static_cast<long double>(now) + std::max(_byteDelayNs, linePause));
        co_await _output(output);
        if (offset == input.size())
        {
            co_return;
        }
        if (++events >= _limits.eventBudget)
        {
            events = 0;
            co_await termaster::lineflow::sleep(std::chrono::milliseconds(0));
        }
    } while (true);
}

QByteArray Pacer::schema()
{
    return R"(version: 1
type: termaster.settings-schema
description: Asynchronous byte and packet pacing settings
content:
  type: object
  x-groups:
    - {id: timing, title: Timing, order: 0}
  properties:
    byteDelayMs:
      x-documentation: A positive delay changes packet boundaries by emitting single-byte packets. Downstream packet-based codecs must account for this.
      type: integer
      minimum: 0
      maximum: 60000
      default: 0
      title: Delay between bytes (ms)
      description: Splits input packets into one-byte output packets.
      x-widget: integer
      x-group: timing
      x-order: 0
    lineDelayMs:
      type: integer
      minimum: 0
      maximum: 60000
      default: 0
      title: Delay after line ending (ms)
      description: Pause after each configured line-ending byte pattern.
      x-widget: integer
      x-group: timing
      x-order: 1
    ending:
      type: string
      default: '\n'
      maxLength: 1024
      title: Line ending byte pattern
      description: 'Escapes: \r, \n, \0, \xHH and \\; other text uses UTF-8.'
      x-widget: stringLineEdit
      x-group: timing
      x-order: 2
    bytesPerSecond:
      x-documentation: Zero disables throughput control. Positive rates work with burstBytes and can split an incoming packet.
      type: integer
      minimum: 0
      maximum: 1000000000
      default: 0
      title: Maximum bytes per second
      description: Zero disables the rate limit; output packets are bounded by the burst.
      x-widget: integer
      x-group: timing
      x-order: 3
    burstBytes:
      x-documentation: Controls chunk size under rate limiting rather than physical device buffering. Runtime byte limits may reduce the effective burst.
      type: integer
      minimum: 1
      maximum: 65536
      default: 64
      title: Maximum rate burst (bytes)
      description: Clamped to the runtime byte limit; larger inputs are split into output packets.
      x-widget: integer
      x-group: timing
      x-order: 4
)";
}

void Pacer::describe(termaster::lineflow::NodeType<Pacer>& node)
{
    node.description(QStringLiteral("Schedule outgoing byte traffic."))
        .documentation(QStringLiteral(R"DOC(## Usage

Configure delays and throughput limits before forwarding input to output.

## Example

With all delay and rate controls disabled, input `41 42` is forwarded without a configured wait.

## Limitations and failures

Timers are approximate; pacing is not evidence of physical device delivery. Queued work is bounded.
)DOC"))
        .related({QStringLiteral("native.timestamp")});

    node.id("native.pacer").name("Pacer").group("Timing");
    node.input("input", &Pacer::_process).title("Data");
    node.output("output", &Pacer::_output).title("Data");
    node.settingsSchema(schema(), [](Pacer& object, QVariantMap& configuration, const ::Processor::Limits& limits) {
        auto&             resolved = configuration;
        const QVariantMap defaults {
            {   "byteDelayMs",     0},
            {   "lineDelayMs",     0},
            {        "ending", "\\n"},
            {"bytesPerSecond",     0},
            {    "burstBytes",    64}
        };
        for (auto it = defaults.cbegin(); it != defaults.cend(); ++it)
        {
            if (!resolved.contains(it.key()))
            {
                resolved.insert(it.key(), it.value());
            }
        }
        const auto integer = [&](const char* key, double minimum, double maximum) {
            const auto value = resolved.value(key);
            const auto type  = value.typeId();
            if (type != QMetaType::Int && type != QMetaType::UInt && type != QMetaType::LongLong
                && type != QMetaType::ULongLong && type != QMetaType::Double)
            {
                return false;
            }
            const auto number = value.toDouble();
            return std::isfinite(number) && number >= minimum && number <= maximum && number == std::floor(number);
        };
        if (!integer("byteDelayMs", 0, 60000) || !integer("lineDelayMs", 0, 60000)
            || !integer("bytesPerSecond", 0, 1000000000) || !integer("burstBytes", 1, 65536))
        {
            throw std::invalid_argument("Pacer timing and burst settings must be integers within their allowed bounds");
        }
        if (resolved.value("ending").typeId() != QMetaType::QString)
        {
            throw std::invalid_argument("Pacer ending must be text");
        }
        QString error;
        auto    ending = decodeEnding(resolved.value("ending").toString(), &error);
        if (!ending)
        {
            throw std::invalid_argument(error.toStdString());
        }
        object._limits      = limits;
        object._ending      = std::move(*ending);
        object._byteDelayNs = resolved.value("byteDelayMs").toLongLong() * 1000000;
        object._lineDelayNs = resolved.value("lineDelayMs").toLongLong() * 1000000;
        object._rate        = resolved.value("bytesPerSecond").toLongLong();
        object._burst       = std::min(qsizetype(resolved.value("burstBytes").toInt()), limits.maxBytes);
        object._prefix.resize(size_t(object._ending.size()));
        qsizetype matched = 0;
        for (qsizetype index = 1; index < object._ending.size(); ++index)
        {
            while (matched > 0 && object._ending[index] != object._ending[matched])
            {
                matched = object._prefix[size_t(matched - 1)];
            }
            if (object._ending[index] == object._ending[matched])
            {
                ++matched;
            }
            object._prefix[size_t(index)] = matched;
        }
    });
}

std::unique_ptr<::Processor> Pacer::create(const QVariantMap&         configuration,
                                           const ::Processor::Limits& limits,
                                           QString*                   error)
{
    termaster::lineflow::Registry registry;
    registry.add<Pacer>();
    return registry.types().first().create(configuration, limits, error);
}
