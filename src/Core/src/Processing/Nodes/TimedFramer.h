#pragma once
#include <Termaster/Lineflow.h>

/** One idle watchdog per non-empty stream. Silence emits via the lifetime route. */
class TimedFramer final : public termaster::lineflow::Processor
{
public:
    static QByteArray                   schema();
    static void                         describe(termaster::lineflow::NodeType<TimedFramer>& node);
    static std::unique_ptr<::Processor> create(const QVariantMap&         configuration,
                                               const ::Processor::Limits& limits,
                                               QString*                   error = nullptr);

private:
    termaster::lineflow::Output _frames;
    QByteArray                  _buffer;
    qsizetype                   _limit    = 0;
    qint64                      _gapNs    = 0;
    qint64                      _lastNs   = 0;
    bool                        _watching = false;

    termaster::lineflow::Task<void> _process(QByteArray data);
    termaster::lineflow::Task<void> _watch();
};
