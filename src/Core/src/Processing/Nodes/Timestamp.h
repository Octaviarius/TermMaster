#pragma once

#include <Termaster/Core/Formatting/CompiledFormat.h>
#include <Termaster/Lineflow.h>
#include <chrono>
#include <functional>
#include <optional>

/** Per-packet clocks and index supplied lazily to a prepared byte format. */
class Timestamp final : public termaster::lineflow::Processor
{
public:
    static QByteArray                   schema();
    static void                         describe(termaster::lineflow::NodeType<Timestamp>&              node,
                                                 std::function<std::chrono::system_clock::time_point()> clock = {});
    static std::unique_ptr<::Processor> create(const QVariantMap&         configuration,
                                               const ::Processor::Limits& limits,
                                               QString*                   error = nullptr);

private:
    FormatSchema                          _schema;
    FormatSchema::Slot<QString>           _datetime = _schema.add<QString>("datetime");
    FormatSchema::Slot<double>            _unix     = _schema.add<double>("unix");
    FormatSchema::Slot<qint64>            _unixMs   = _schema.add<qint64>("unix_ms");
    FormatSchema::Slot<qint64>            _unixUs   = _schema.add<qint64>("unix_us");
    FormatSchema::Slot<qint64>            _unixNs   = _schema.add<qint64>("unix_ns");
    FormatSchema::Slot<double>            _steady   = _schema.add<double>("steady");
    FormatSchema::Slot<qint64>            _steadyMs = _schema.add<qint64>("steady_ms");
    FormatSchema::Slot<qint64>            _steadyUs = _schema.add<qint64>("steady_us");
    FormatSchema::Slot<qint64>            _steadyNs = _schema.add<qint64>("steady_ns");
    FormatSchema::Slot<quint64>           _index    = _schema.add<quint64>("index");
    FormatSchema::Slot<QByteArrayView>    _packet   = _schema.add<QByteArrayView>("packet");
    std::shared_ptr<const CompiledFormat> _compiled;
    std::optional<FormatSchema::Values>   _values;
    QString                               _format;
    bool                                  _utc         = false;
    quint64                               _packetIndex = 0;

    termaster::lineflow::Output                            _output;
    std::function<std::chrono::system_clock::time_point()> _clock;
    qsizetype                                              _maximumBytes = 0;

    static qint64 _bootNanoseconds(QString& error);
    QByteArray    _process(QByteArray input);
};
