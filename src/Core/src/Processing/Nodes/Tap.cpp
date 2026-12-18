#include "Tap.h"

#include <QPointer>
#include <QTimer>
#include <algorithm>
#include <stdexcept>

void Tap::describe(termaster::lineflow::NodeType<Tap>& node, std::shared_ptr<::Processor> branch)
{
    node.description(QStringLiteral("Observe packets through a separate branch."))
        .documentation(QStringLiteral(R"DOC(## Usage

Send a copy through the configured 1x1 branch while retaining the main packet. Branch output is discarded.

## Example

Main input `41 00` remains `41 00` regardless of branch transformations.

## Limitations and failures

The branch must be 1x1. Branch errors stop processing; this is not durable recording.
)DOC"))
        .related({QStringLiteral("native.bypass")});

    node.id("native.tap")
        .name("Tap")
        .group("Control")
        .failStop()
        .composition("tap",
                     {
                         {"channels",               1},
                         {   "nodes", QVariantList {}}
    },
                     {{"compositionTemplate", true}, {"helpTopic", "processing.tap"}});
    node.input("input", &Tap::_process).title("Data").returns(&Tap::_output);
    node.output("output", &Tap::_output).title("Data");
    node.settingsSchema(schema(), [branch](Tap& self, QVariantMap&, const ::Processor::Limits& limits) {
        if (limits.maxSteps <= 0 || (branch && (branch->inputCount() != 1 || branch->outputCount() != 1)))
        {
            throw std::invalid_argument("Tap requires a 1x1 branch and positive processing limits");
        }
        self._limits = limits;
        self._branch = branch;
        if (self._branch)
        {
            QPointer<Tap> guard(&self);
            self._branch->setOutputHandler([guard](Chunk output) {
                if (guard && !guard->_stopped && output.port != 0)
                {
                    guard->_fail(QStringLiteral("Tap branch emitted an invalid output port"));
                }
            });
            self._branch->setErrorHandler([guard](QString error) {
                if (guard && !guard->_stopped)
                {
                    guard->_fail(QStringLiteral("Tap branch: ") + error.left(4096));
                }
            });
        }
        if (branch)
        {
            self.ctx().manage([branch](auto ready) { branch->activate(std::move(ready)); },
                              [&self](auto done) { self.cancel(std::move(done)); });
        }
    });
}

QByteArray Tap::schema()
{
    return R"(version: 1
type: termaster.settings-schema
description: Tap copy branch configuration
content:
  type: object
)";
}

std::unique_ptr<::Processor> Tap::compose(std::shared_ptr<::Processor> branch,
                                          QVariantMap                  configuration,
                                          ::Processor::Limits          limits,
                                          QString*                     error)
{
    termaster::lineflow::Registry registry;
    registry.add<Tap>(std::move(branch));
    return registry.types().first().create(configuration, limits, error);
}

QByteArray Tap::_process(QByteArray input)
{
    if (_stopped)
    {
        throw std::runtime_error("Tap is stopped");
    }
    if (_branch)
    {
        if (_queue.size() + size_t(_busy) >= size_t(_limits.maxChunks)
            || input.size() > _limits.maxBytes - _pendingBytes)
        {
            _stopped = true;
            _cancelBranch();
            throw std::runtime_error("Tap copy branch queue limit exceeded");
        }
        Chunk copy {QByteArray(input.constData(), input.size()), 0};
        _pendingBytes += copy.bytes.size();
        _queue.push_back(std::move(copy));
        _schedule();
    }
    return input;
}

void Tap::cancel(std::function<void()> quiescent)
{
    _stopped = true;
    _failure.clear();
    if (_quiescent)
    {
        if (quiescent)
        {
            quiescent();
        }
        return;
    }
    if (quiescent)
    {
        _cancelCallbacks.push_back(std::move(quiescent));
    }
    _cancelBranch();
}

void Tap::_schedule(int delay)
{
    if (_stopped || _scheduled || _busy || _queue.empty())
    {
        return;
    }
    _scheduled = true;
    QTimer::singleShot(delay, this, [this] {
        _scheduled = false;
        _pump();
    });
}

void Tap::_pump()
{
    if (_stopped || _busy || _queue.empty())
    {
        return;
    }
    auto input = std::move(_queue.front());
    _queue.pop_front();
    const auto retry         = input;
    _activeBytes             = input.bytes.size();
    _outputBytes             = 0;
    _outputChunks            = 0;
    _busy                    = true;
    const auto    generation = _generation;
    QPointer<Tap> guard(this);
    const auto    result = _branch->accept(std::move(input),
                                           {[guard, generation](Chunk output) {
                                             if (!guard || guard->_stopped || guard->_generation != generation)
                                             {
                                                 return;
                                             }
                                             if (output.port != 0
                                                 || output.bytes.size() > guard->_limits.maxBytes - guard->_outputBytes
                                                 || guard->_outputChunks
                                                        >= std::max(guard->_limits.maxBytes, guard->_limits.maxChunks))
                                             {
                                                 guard->_fail(QStringLiteral("Tap branch output limit exceeded"));
                                                 return;
                                             }
                                             guard->_outputBytes += output.bytes.size();
                                             ++guard->_outputChunks;
                                            },
                                            [guard, generation](QString error) {
                                             if (!guard || guard->_stopped || guard->_generation != generation)
                                             {
                                                 return;
                                             }
                                             guard->_busy          = false;
                                             guard->_pendingBytes -= guard->_activeBytes;
                                             guard->_activeBytes   = 0;
                                             if (!error.isEmpty())
                                             {
                                                 guard->_fail(QStringLiteral("Tap branch: ") + error.left(4096));
                                             }
                                             else
                                             {
                                                 guard->_schedule();
                                             }
                                            }});
    if (!guard || _stopped || _generation != generation)
    {
        return;
    }
    if (result == AcceptResult::WouldBlock)
    {
        _busy        = false;
        _activeBytes = 0;
        _queue.push_front(retry);
        _schedule(1);
    }
    else if (result == AcceptResult::Rejected)
    {
        _fail(QStringLiteral("Tap copy branch rejected a packet"));
    }
}

void Tap::_fail(QString error)
{
    if (_stopped)
    {
        return;
    }
    _stopped = true;
    _failure = std::move(error);
    _cancelBranch();
}

void Tap::_cancelBranch()
{
    if (_cancelling || _quiescent)
    {
        return;
    }
    _cancelling = true;
    ++_generation;
    _queue.clear();
    _pendingBytes = 0;
    _activeBytes  = 0;
    if (!_branch)
    {
        _cancelled();
        return;
    }
    _branch->setOutputHandler({});
    _branch->setErrorHandler({});
    QPointer<Tap> guard(this);
    _branch->cancel([guard] {
        if (guard)
        {
            guard->_cancelled();
        }
    });
}

void Tap::_cancelled()
{
    if (_quiescent)
    {
        return;
    }
    _quiescent     = true;
    _busy          = false;
    auto callbacks = std::move(_cancelCallbacks);
    auto error     = std::move(_failure);
    if (!error.isEmpty())
    {
        ctx().fail(std::move(error));
    }
    for (auto& callback : callbacks)
    {
        if (callback)
        {
            callback();
        }
    }
}
