#pragma once

#include <Termaster/Lineflow.h>
#include <memory>
#include <vector>

/** Stateful delimiter/size byte framer. Calls and callbacks use the owning thread. */
class Framer final : public termaster::lineflow::Processor
{
public:
    static QByteArray                   schema();
    static void                         describe(termaster::lineflow::NodeType<Framer>& node);
    static std::unique_ptr<::Processor> create(const QVariantMap&         configuration,
                                               const ::Processor::Limits& limits,
                                               QString*                   error = nullptr);

    void stop();

private:
    ::Processor::Limits         _limits;
    QByteArray                  _ending;
    qsizetype                   _frameSize     = 0;
    bool                        _includeEnding = false;
    bool                        _emitEmpty     = true;
    std::vector<qsizetype>      _prefix;
    QByteArray                  _buffer;
    qsizetype                   _matched = 0;
    termaster::lineflow::Output _output;

    void              _configure(QVariantMap& resolved, const ::Processor::Limits& limits);
    QList<QByteArray> _process(QByteArray input);
};
