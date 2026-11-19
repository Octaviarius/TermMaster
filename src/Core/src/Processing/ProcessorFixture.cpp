#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QScopeGuard>
#include <QThread>
#include <Termaster/Core/Processing/ProcessorFixture.h>

QVariantMap ProcessorFixture::run(std::shared_ptr<const ProcessorRegistry::Prepared> prepared,
                                  const QString&                                     directory,
                                  int                                                port,
                                  const QByteArray&                                  data,
                                  int                                                durationMs,
                                  QString*                                           error,
                                  std::shared_ptr<std::atomic_bool>                  cancelled)
{
    if (error)
    {
        error->clear();
    }
    if (!prepared)
    {
        if (error)
        {
            *error = "Processor test requires a prepared snapshot";
        }
        return {};
    }
    // Failed composite factories can also leave queued child retirements.
    const auto drain   = qScopeGuard([&] {
        while (prepared->activeInstancesOnCurrentThread())
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            QThread::msleep(1);
        }
    });
    auto       runtime = prepared->instantiate({}, error, directory);
    if (!runtime)
    {
        return {};
    }
    const auto           limits = prepared->limits();
    QVariantList         outputs;
    bool                 completed  = false;
    bool                 accepted   = false;
    bool                 stopped    = false;
    qsizetype            totalBytes = 0;
    QString              failure;
    Processor::Callbacks callbacks {[&](Processor::Chunk chunk) {
                                        if (outputs.size() >= limits.maxChunks
                                            || chunk.bytes.size() > limits.maxBytes - totalBytes)
                                        {
                                            failure   = "Processor test output exceeded limits";
                                            completed = true;
                                            return;
                                        }
                                        totalBytes += chunk.bytes.size();
                                        outputs.append(QVariantMap {
                                            {"port",  chunk.port},
                                            {"data", chunk.bytes}
                                        });
                                    },
                                    [&](QString reason) {
                                        if (!reason.isEmpty() || failure.isEmpty())
                                        {
                                            failure = std::move(reason);
                                        }
                                        completed = true;
                                    }};
    runtime->setErrorHandler([&](QString reason) {
        failure   = std::move(reason);
        completed = true;
    });
    // Keep callback state alive through cancellation even if a provider throws.
    const auto    stopOnFailure = qScopeGuard([&] {
        if (!runtime)
        {
            return;
        }
        runtime->setOutputHandler({});
        runtime->setErrorHandler({});
        runtime->cancel([&] { stopped = true; });
        while (!stopped)
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            QThread::msleep(1);
        }
        runtime.reset();
    });
    QElapsedTimer elapsed;
    elapsed.start();
    while (!completed)
    {
        if ((cancelled && *cancelled) || elapsed.elapsed() >= durationMs)
        {
            failure = "Processor test cancelled or timed out";
            break;
        }
        if (!accepted)
        {
            const auto result = runtime->accept({data, port}, callbacks);
            accepted          = result == Processor::AcceptResult::Accepted;
            if (result == Processor::AcceptResult::Rejected)
            {
                failure = "Processor test rejected the input port or packet";
                break;
            }
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1);
    }
    runtime->cancel([&] { stopped = true; });
    while (!stopped)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1);
    }
    const auto diagnostics = runtime->diagnostics() + failure;
    runtime.reset();
    if (error)
    {
        *error = failure;
    }
    return {
        {    "outputs",     outputs},
        {"diagnostics", diagnostics}
    };
}
