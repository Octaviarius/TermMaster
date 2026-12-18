#pragma once
#include <Termaster/Lineflow.h>
#include <memory>

/** Bounded binary PCRE2 stream framing on the runtime owner thread. */
class PatternFramer final : public termaster::lineflow::Processor
{
public:
    static QByteArray                   schema();
    static void                         describe(termaster::lineflow::NodeType<PatternFramer>& node);
    static std::unique_ptr<::Processor> create(const QVariantMap&         configuration,
                                               const ::Processor::Limits& limits,
                                               QString*                   error = nullptr);
    PatternFramer();
    ~PatternFramer();
    Q_DISABLE_COPY_MOVE(PatternFramer)
private:
    struct Data;
    ::Processor::Limits         _limits;
    std::unique_ptr<Data>       _data;
    QByteArray                  _buffer;
    qsizetype                   _searchOffset = 0;
    termaster::lineflow::Output _output;
    void                        _configure(QVariantMap& resolved, const ::Processor::Limits& limits);
    QList<QByteArray>           _process(QByteArray input);
};
