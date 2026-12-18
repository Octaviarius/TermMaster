#include "EmbeddedService.h"

#include "Codeflow.h"
#include "EmbeddedRuntime.h"

#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QThread>

namespace
{
bool fail(QString* error, const QString& message)
{
    if (error)
    {
        *error = message;
    }
    return false;
}

QString resolvedExecutable(QString path)
{
    if (QFileInfo(path).isRelative())
    {
        path = QStandardPaths::findExecutable(path);
    }
    return QFileInfo(path).canonicalFilePath();
}

/** The helper processor is destroyed before releasing its runtime/library lease. */
class LeasedProcessor final : public Processor
{
public:
    LeasedProcessor(std::shared_ptr<EmbeddedService> owner,
                    std::unique_ptr<Processor>       processor,
                    QVariantMap                      configuration) :
        _owner(std::move(owner)), _processor(std::move(processor)), _configuration(std::move(configuration))
    {
    }
    QVariantMap configuration() const override
    {
        return _configuration;
    }
    QString diagnostics() const override
    {
        return _processor->diagnostics();
    }
    int inputCount() const override
    {
        return _processor->inputCount();
    }
    int outputCount() const override
    {
        return _processor->outputCount();
    }
    QString inputName(int port) const override
    {
        return _processor->inputName(port);
    }
    QString outputName(int port) const override
    {
        return _processor->outputName(port);
    }
    void setOutputHandler(std::function<void(Chunk)> handler) override
    {
        _processor->setOutputHandler(std::move(handler));
    }
    void setAdmissionHandler(Admit handler) override
    {
        _processor->setAdmissionHandler(std::move(handler));
    }
    void activate(std::function<void(QString)> ready) override
    {
        _processor->activate(std::move(ready));
    }
    void setErrorHandler(std::function<void(QString)> handler) override
    {
        _processor->setErrorHandler(std::move(handler));
    }
    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        return _processor->accept(std::move(input), std::move(callbacks));
    }
    void cancel(std::function<void()> done) override
    {
        _processor->cancel(std::move(done));
    }

private:
    std::shared_ptr<EmbeddedService> _owner;
    std::unique_ptr<Processor>       _processor;
    QVariantMap                      _configuration;
};
} // namespace

struct EmbeddedService::Data
{
    using Start  = EmbeddedRuntime* (*)(const QString&, const QString&, const QString&, QString*);
    using Stop   = bool (*)(EmbeddedRuntime*, QString*);
    using Create = Processor* (*)(const QVariantMap&, const QVariantMap&, const Processor::Limits&, QString*);

    QMutex           mutex;
    QThread          thread;
    QObject*         context = nullptr;
    QLibrary         python;
    QLibrary         helper;
    EmbeddedRuntime* runtime = nullptr;
    Stop             stop    = nullptr;
    Create           create  = nullptr;
};

EmbeddedService::EmbeddedService() : _data(std::make_unique<Data>())
{
}

EmbeddedService::~EmbeddedService()
{
    bool    stopped = true;
    QString error;
    if (_data->context)
    {
        QMetaObject::invokeMethod(
            _data->context,
            [this, &stopped, &error] {
                if (_data->runtime)
                {
                    stopped = _data->stop(_data->runtime, &error);
                    if (stopped)
                    {
                        _data->runtime = nullptr;
                    }
                }
            },
            Qt::BlockingQueuedConnection);
        if (!error.isEmpty())
        {
            qWarning("Embedded Python shutdown: %s", qPrintable(error));
        }
        if (!stopped)
        {
            // A violated lifetime contract must not unload code under a live
            // interpreter. Retain the owner thread and libraries in this case.
            _data.release();
            return;
        }
        _data->thread.quit();
        _data->thread.wait();
    }
    _data->helper.unload();
    _data->python.unload();
}

bool EmbeddedService::compatible(const QVariantMap& source, QString* error)
{
#ifndef TERMASTER_EMBEDDED_PYTHON_HOME
    Q_UNUSED(source)
    return fail(error, "Embedded Python is unavailable in this build; select Process execution");
#else
    auto executable = source.value("python").toString();
    if (executable.isEmpty())
    {
        executable = Codeflow::defaultPython();
    }
    const auto selected  = resolvedExecutable(executable);
    const auto supported = resolvedExecutable(QStringLiteral(TERMASTER_EMBEDDED_PYTHON_EXECUTABLE));
    if (selected.isEmpty() || supported.isEmpty() || selected.compare(supported, Qt::CaseInsensitive) != 0)
    {
        return fail(error,
                    "Embedded execution requires the configured base Python interpreter: "
                        + QStringLiteral(TERMASTER_EMBEDDED_PYTHON_EXECUTABLE)
                        + ". Virtual environments and other Python installations require Process execution");
    }
    if (!source.value("description").toMap().value("nodes").toMap().isEmpty())
    {
        return fail(error, "Embedded execution does not support declared Node children; select Process execution");
    }
    if (!QFileInfo::exists(QStringLiteral(TERMASTER_EMBEDDED_PYTHON_LIBRARY)))
    {
        return fail(error, "The configured embedded Python runtime library is unavailable");
    }
    return true;
#endif
}

std::unique_ptr<Processor> EmbeddedService::create(const QVariantMap&       source,
                                                   const QVariantMap&       parameters,
                                                   const Processor::Limits& limits,
                                                   const QVariantMap&       reported,
                                                   QString*                 error)
{
    if (!compatible(source, error))
    {
        return {};
    }
#ifdef TERMASTER_EMBEDDED_PYTHON_HOME
    {
        QMutexLocker lock(&_data->mutex);
        if (!_data->runtime)
        {
            _data->python.setFileName(QStringLiteral(TERMASTER_EMBEDDED_PYTHON_LIBRARY));
            _data->python.setLoadHints(QLibrary::ExportExternalSymbolsHint);
            if (!_data->python.load())
            {
                fail(error, "Cannot load installed CPython runtime: " + _data->python.errorString());
                return {};
            }
            const auto sdk    = QFileInfo(Codeflow::hostScript()).absolutePath();
            auto       helper = QDir(sdk).absoluteFilePath("../" + QStringLiteral(TERMASTER_EMBEDDED_HELPER_NAME));
            if (!QFileInfo::exists(helper))
            {
                helper = QStringLiteral(TERMASTER_EMBEDDED_HELPER_FILE);
            }
            _data->helper.setFileName(helper);
            if (!_data->helper.load())
            {
                fail(error, "Cannot load embedded Python helper: " + _data->helper.errorString());
                return {};
            }
            const auto start = reinterpret_cast<Data::Start>(_data->helper.resolve("termasterEmbeddedStart"));
            _data->stop      = reinterpret_cast<Data::Stop>(_data->helper.resolve("termasterEmbeddedStop"));
            _data->create    = reinterpret_cast<Data::Create>(_data->helper.resolve("termasterEmbeddedCreate"));
            if (!start || !_data->stop || !_data->create)
            {
                fail(error, "Embedded Python helper ABI is unavailable");
                return {};
            }
            if (!_data->context)
            {
                _data->context = new QObject;
                _data->context->moveToThread(&_data->thread);
                QObject::connect(&_data->thread, &QThread::finished, _data->context, &QObject::deleteLater);
                _data->thread.start();
            }
            QMetaObject::invokeMethod(
                _data->context,
                [&] {
                    _data->runtime = start(QStringLiteral(TERMASTER_EMBEDDED_PYTHON_HOME),
                                           sdk,
                                           QDir(sdk).filePath("EmbeddedHost.py"),
                                           error);
                },
                Qt::BlockingQueuedConnection);
            if (!_data->runtime)
            {
                return {};
            }
        }
    }
    auto processor = std::unique_ptr<Processor>(_data->create(source, parameters, limits, error));
    if (processor)
    {
        return std::make_unique<LeasedProcessor>(shared_from_this(),
                                                 std::move(processor),
                                                 reported.isEmpty() ? parameters : reported);
    }
#endif
    return {};
}
