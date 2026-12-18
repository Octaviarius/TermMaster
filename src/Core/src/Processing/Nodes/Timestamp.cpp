#include "Timestamp.h"

#include <QDateTime>
#include <QScopeGuard>
#include <QTimeZone>
#include <chrono>
#include <limits>
#include <stdexcept>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <time.h>
#endif

QByteArray Timestamp::schema()
{
    return R"(version: 1
type: termaster.settings-schema
description: Per-packet timestamp settings
content:
  type: object
  x-widget: timestampPreview
  properties:
    format:
      x-documentation: Only variables used by the output template are evaluated. Wall-clock time may move forward or backward independently of steady time.
      type: string
      title: Date and time format
      description: "Qt date/time format for {datetime}: yyyy-MM-dd HH:mm:ss.zzz. Single-quoted words are literal. Unused variables are not evaluated."
      maxLength: 512
      default: 'yyyy-MM-dd HH:mm:ss.zzz'
      x-order: 1
    timeZone:
      type: string
      title: Time zone
      description: 'Local or UTC for {datetime}. Unix and boot-relative clocks are unaffected.'
      enum: [local, utc]
      x-widget-options:
        variantTitles: {local: Local, utc: UTC}
      default: local
      x-order: 2
    template:
      x-documentation: Payload insertion preserves arbitrary bytes including NUL. The template can omit or repeat payload insertion, so configure it deliberately.
      type: string
      title: Output template
      description: 'Fields: {datetime}, {unix:.6f}, {unix_ms}, {unix_us}, {unix_ns}, {steady:.6f}, {steady_ms}, {steady_us}, {steady_ns}, {index:03}, {packet}. steady measures boot-relative time including sleep. Braces: {{ }}. Byte escapes: \e \r \n \t \0 \\ \xHH. ANSI example: \e[90m[{datetime}]\e[0m {packet}.'
      maxLength: 4096
      default: '[{datetime}] {packet}'
      x-order: 3
)";
}

void Timestamp::describe(termaster::lineflow::NodeType<Timestamp>&              node,
                         std::function<std::chrono::system_clock::time_point()> clock)
{
    node.description(QStringLiteral("Insert a formatted wall-clock timestamp."))
        .documentation(QStringLiteral(R"DOC(## Usage

Use the template to place datetime text around each packet. Payload bytes remain byte data.

## Example

With template set to {packet}, input `41 00` produces `41 00`.

## Limitations and failures

Wall-clock time can jump. Invalid templates, time zones and oversized output fail validation or processing.
)DOC"))
        .related({QStringLiteral("native.pacer")});

    node.id("native.timestamp").name("Timestamp").group("Timing");
    node.input("input", &Timestamp::_process).title("Data").returns(&Timestamp::_output);
    node.output("output", &Timestamp::_output).title("Data");
    node.settingsSchema(schema(),
                        [clock](Timestamp& object, QVariantMap& configuration, const ::Processor::Limits& limits) {
                            if (!configuration.contains("timeZone"))
                            {
                                configuration.insert("timeZone", "local");
                            }
                            if (!configuration.contains("format"))
                            {
                                configuration.insert("format", "yyyy-MM-dd HH:mm:ss.zzz");
                            }
                            if (!configuration.contains("template"))
                            {
                                configuration.insert("template", "[{datetime}] {packet}");
                            }
                            const auto zone = configuration.value("timeZone");
                            if (zone.typeId() != QMetaType::QString || (zone != "local" && zone != "utc"))
                            {
                                throw std::invalid_argument("Timestamp requires a local or utc time zone");
                            }
                            const auto format = configuration.value("format");
                            if (format.typeId() != QMetaType::QString || format.toString().size() > 512)
                            {
                                throw std::invalid_argument(
                                    "Datetime format must be a string of at most 512 characters");
                            }
                            const auto text = configuration.value("template");
                            if (text.typeId() != QMetaType::QString || text.toString().size() > 4096)
                            {
                                throw std::invalid_argument(
                                    "Timestamp template must be a string of at most 4096 characters");
                            }
                            object._format       = format.toString();
                            object._utc          = zone == "utc";
                            object._clock        = clock ? clock :
                                                           std::function<std::chrono::system_clock::time_point()>(
                                                               std::chrono::system_clock::now);
                            object._maximumBytes = limits.maxBytes;
                            QString error;
                            object._compiled = CompiledFormat::compile(text.toString(), object._schema, &error);
                            if (!object._compiled)
                            {
                                throw std::invalid_argument(error.toStdString());
                            }
                            object._values.emplace(object._schema.createValues());
                        });
}

std::unique_ptr<::Processor> Timestamp::create(const QVariantMap&         configuration,
                                               const ::Processor::Limits& limits,
                                               QString*                   error)
{
    termaster::lineflow::Registry registry;
    registry.add<Timestamp>();
    return registry.types().first().create(configuration, limits, error);
}

qint64 Timestamp::_bootNanoseconds(QString& error)
{
#ifdef Q_OS_WIN
    ULONGLONG ticks = 0;
    QueryInterruptTimePrecise(&ticks);
    if (ticks <= quint64(std::numeric_limits<qint64>::max() / 100))
    {
        return qint64(ticks * 100);
    }
#elif defined(Q_OS_LINUX)
    timespec value {};
    if (clock_gettime(CLOCK_BOOTTIME, &value) == 0 && value.tv_sec >= 0
        && value.tv_sec <= (std::numeric_limits<qint64>::max() - value.tv_nsec) / 1000000000)
    {
        return qint64(value.tv_sec) * 1000000000 + value.tv_nsec;
    }
#endif
    error = QStringLiteral("Boot-relative clock is unavailable or outside its supported range");
    return -1;
}

QByteArray Timestamp::_process(QByteArray input)
{
    const auto clear = qScopeGuard([this] { _values->clear(); });
    QByteArray output;
    QString    error;
    if (_packetIndex == std::numeric_limits<quint64>::max())
    {
        throw std::runtime_error("Timestamp packet index exhausted");
    }
    _values->set(_index, ++_packetIndex);
    if (_compiled->uses(_packet))
    {
        _values->set(_packet, QByteArrayView(input));
    }

    using namespace std::chrono;
    if (_compiled->uses(_datetime) || _compiled->uses(_unix) || _compiled->uses(_unixMs) || _compiled->uses(_unixUs)
        || _compiled->uses(_unixNs))
    {
        const auto wall = _clock().time_since_epoch();
        if (_compiled->uses(_datetime))
        {
            auto date = QDateTime::fromMSecsSinceEpoch(duration_cast<milliseconds>(wall).count(), QTimeZone::UTC);
            if (!_utc)
            {
                date = date.toLocalTime();
            }
            _values->set(_datetime, date.toString(_format));
        }
        if (_compiled->uses(_unix))
        {
            _values->set(_unix, duration<double>(wall).count());
        }
        if (_compiled->uses(_unixMs))
        {
            _values->set(_unixMs, qint64(duration_cast<milliseconds>(wall).count()));
        }
        if (_compiled->uses(_unixUs))
        {
            _values->set(_unixUs, qint64(duration_cast<microseconds>(wall).count()));
        }
        if (_compiled->uses(_unixNs))
        {
            _values->set(_unixNs, qint64(duration_cast<nanoseconds>(wall).count()));
        }
    }
    if (_compiled->uses(_steady) || _compiled->uses(_steadyMs) || _compiled->uses(_steadyUs)
        || _compiled->uses(_steadyNs))
    {
        const auto ns = _bootNanoseconds(error);
        if (!error.isEmpty())
        {
            throw std::runtime_error(error.toStdString());
        }
        if (_compiled->uses(_steady))
        {
            _values->set(_steady, double(ns) / 1000000000.0);
        }
        if (_compiled->uses(_steadyMs))
        {
            _values->set(_steadyMs, ns / 1000000);
        }
        if (_compiled->uses(_steadyUs))
        {
            _values->set(_steadyUs, ns / 1000);
        }
        if (_compiled->uses(_steadyNs))
        {
            _values->set(_steadyNs, ns);
        }
    }

    _compiled->render(*_values, output, _maximumBytes, &error);
    if (!error.isEmpty())
    {
        throw std::runtime_error(error.toStdString());
    }
    return output;
}
