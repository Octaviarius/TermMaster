#pragma once

#include <Termaster/Lineflow.h>
#include <memory>
#include <vector>

/** Owner-thread byte pacer. Byte spacing, line pauses and rate limits are concurrent
 * constraints; the longest applicable wait wins. Configured timing splits packets into
 * ordered output packets. Timing and explicit ending-match state survive invocations.
 * One owned input and one output fragment are resident; maxChunks does not limit the total
 * number of fragments emitted over time. Input and burst sizes respect maxBytes.
 */
class Pacer final : public termaster::lineflow::Processor
{
public:
    static QByteArray                   schema();
    static void                         describe(termaster::lineflow::NodeType<Pacer>& node);
    static std::unique_ptr<::Processor> create(const QVariantMap&         configuration,
                                               const ::Processor::Limits& limits,
                                               QString*                   error = nullptr);

private:
    struct Fragment
    {
        qsizetype length  = 0;
        qsizetype matched = 0;
        qsizetype endings = 0;
    };

    ::Processor::Limits         _limits;
    QByteArray                  _ending;
    std::vector<qsizetype>      _prefix;
    qint64                      _byteDelayNs = 0;
    qint64                      _lineDelayNs = 0;
    qint64                      _rate        = 0;
    qsizetype                   _burst       = 0;
    qsizetype                   _matched     = 0;
    termaster::lineflow::Output _output;
    qint64                      _timingReadyNs = 0;
    qint64                      _rateFinishNs  = 0;

    Fragment                        _nextFragment(const QByteArray& bytes, qsizetype offset, qsizetype matched) const;
    termaster::lineflow::Task<void> _process(QByteArray input);
};
