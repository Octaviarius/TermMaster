#include "TimedFramer.h"

#include <cmath>

namespace lf = termaster::lineflow;

void TimedFramer::describe(lf::NodeType<TimedFramer>& node)
{
    node.description(QStringLiteral("Collect stream bytes until an idle gap."))
        .documentation(QStringLiteral(R"DOC(## Usage

Append incoming stream chunks and emit frames after gapMs of inactivity.

## Example

Receive `41`, then `42` before the gap expires: frames emits `41 42` after the idle gap.

## Limitations and failures

Scheduling is not real-time. Buffered bytes are bounded by host limits; overflow fails processing.
)DOC"))
        .related({QStringLiteral("native.framer")});

    node.id("native.timed-framer").name("Timed Framer").group("Framing").failStop();
    node.input("incoming", &TimedFramer::_process).title("Stream");
    node.output("frames", &TimedFramer::_frames).title("Frames").independent();
    node.settingsSchema(schema(), [](TimedFramer& self, QVariantMap& values, const ::Processor::Limits& limits) {
        if (limits.maxSteps <= 0)
        {
            throw std::invalid_argument("Timed Framer runtime limits must be positive");
        }
        const auto value  = values.value("gapMs", 20);
        const auto type   = value.typeId();
        const auto number = value.toDouble();
        if ((type != QMetaType::Int && type != QMetaType::UInt && type != QMetaType::LongLong
             && type != QMetaType::ULongLong && type != QMetaType::Double)
            || !std::isfinite(number) || number < 1 || number > 60000 || number != std::floor(number))
        {
            throw std::invalid_argument("Timed Framer gapMs must be an integer from 1 to 60000");
        }
        values.insert("gapMs", value);
        self._gapNs = value.toLongLong() * 1000000;
        self._limit = limits.maxBytes;
    });
}

std::unique_ptr<::Processor> TimedFramer::create(const QVariantMap&         configuration,
                                                 const ::Processor::Limits& limits,
                                                 QString*                   error)
{
    lf::Registry registry;
    registry.add<TimedFramer>();
    return registry.types().first().create(configuration, limits, error);
}

lf::Task<void> TimedFramer::_process(QByteArray data)
{
    if (!_buffer.isEmpty() && ctx().elapsedNs() - _lastNs >= _gapNs)
    {
        co_await _frames(std::exchange(_buffer, {}));
    }
    if (data.size() > _limit - _buffer.size())
    {
        _buffer.clear();
        throw std::length_error("Timed Framer buffer exceeds the runtime byte limit");
    }
    if (!data.isEmpty())
    {
        _buffer.append(data);
        _lastNs = ctx().elapsedNs();
        if (!_watching)
        {
            _watching = true;
            ctx().createTask(_watch());
        }
    }
}

lf::Task<void> TimedFramer::_watch()
{
    while (!_buffer.isEmpty())
    {
        const auto remaining = _gapNs - (ctx().elapsedNs() - _lastNs);
        if (remaining > 0)
        {
            co_await lf::sleep(std::chrono::milliseconds((remaining + 999999) / 1000000));
            continue;
        }
        co_await _frames(std::exchange(_buffer, {}));
    }
    _watching = false;
}

QByteArray TimedFramer::schema()
{
    return R"(version: 1
type: termaster.settings-schema
description: Idle-gap byte framing settings
content:
  type: object
  x-groups:
    - {id: framing, title: Framing, order: 0}
  properties:
    gapMs:
      x-documentation: Nonempty packets restart the silence interval. Timer scheduling may emit later than the requested threshold; cancellation discards incomplete buffered data.
      type: integer
      minimum: 1
      maximum: 60000
      default: 20
      title: Idle gap (ms)
      description: Emits buffered bytes after silence. Empty packets do not reset the gap.
      x-widget: integer
      x-group: framing
      x-order: 0
)";
}
