#pragma once

#include <Termaster/Lineflow.h>
#include <deque>
#include <memory>
#include <vector>

/** One unchanged main output plus an independently queued, discarded-output branch.
 * All state and callbacks belong to the graph thread. A branch error or queue
 * overflow fails the Tap; cancellation joins the owned branch before acknowledgement.
 */
class Tap final : public QObject, public termaster::lineflow::Processor
{
public:
    static QByteArray schema();
    static void       describe(termaster::lineflow::NodeType<Tap>& node, std::shared_ptr<::Processor> branch = {});
    static std::unique_ptr<::Processor> compose(std::shared_ptr<::Processor> branch,
                                                QVariantMap                  configuration,
                                                ::Processor::Limits          limits,
                                                QString*                     error = nullptr);

private:
    using Chunk        = ::Processor::Chunk;
    using AcceptResult = ::Processor::AcceptResult;
    using Limits       = ::Processor::Limits;
    termaster::lineflow::Output        _output;
    Limits                             _limits;
    std::shared_ptr<::Processor>       _branch;
    std::deque<Chunk>                  _queue;
    std::vector<std::function<void()>> _cancelCallbacks;
    qsizetype                          _pendingBytes = 0;
    qsizetype                          _activeBytes  = 0;
    qsizetype                          _outputBytes  = 0;
    qsizetype                          _outputChunks = 0;
    quint64                            _generation   = 0;
    bool                               _busy         = false;
    bool                               _scheduled    = false;
    bool                               _stopped      = false;
    bool                               _cancelling   = false;
    bool                               _quiescent    = false;
    QString                            _failure;

    QByteArray _process(QByteArray input);
    void       cancel(std::function<void()> quiescent);
    void       _schedule(int delay = 0);
    void       _pump();
    void       _fail(QString error);
    void       _cancelBranch();
    void       _cancelled();
};
