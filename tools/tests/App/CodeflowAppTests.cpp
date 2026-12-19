#include "../Processing/CodeflowFixture.h"
#include "Codeflow.h"
#include "Gui/Processing/SourceEditorDialog.h"
#include "Gui/Terminal/TerminalController.h"

#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScopeGuard>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBrowser>
#include <QTextEdit>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <Termaster/App/App.h>
#include <Termaster/Core/CommandRegistry.h>
#include <Termaster/Core/Gui/Help/HelpBrowser.h>
#include <Termaster/Core/Gui/Terminal/TerminalDisplay.h>
#include <Termaster/Core/Plugin/PluginManager.h>
#include <Termaster/Core/Workspace.h>

/** Loopback-only acceptance of the application-owned Codeflow lifecycle. */
class CodeflowAppTests final : public QObject
{
    Q_OBJECT
public:
    explicit CodeflowAppTests(App& app) : _app(app)
    {
    }

private:
    App& _app;

    Q_SLOT void initTestCase()
    {
        const auto   source      = QFileInfo(TERMASTER_PYTHON_PLUGIN_FILE).absolutePath();
        const auto   destination = QDir(_app.plugins().directory()).filePath("PythonProcessor/bin");
        QDirIterator files(source, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext())
        {
            const auto file   = files.next();
            const auto target = QDir(destination).filePath(QDir(source).relativeFilePath(file));
            QVERIFY(QDir().mkpath(QFileInfo(target).absolutePath()));
            QVERIFY2(QFile::copy(file, target), qPrintable(target));
        }
        QString error;
        QVERIFY2(_app.plugins().rescan(&error), qPrintable(error));
        QVERIFY2(_app.plugins().setEnabled("PythonProcessor", true, &error), qPrintable(error));
        QVERIFY(_app.plugins().processors().sourceTools("codeflow"));
        for (const auto& entry : _app.plugins().plugins())
        {
            QVERIFY2(!entry.info.id.isEmpty(), qPrintable(entry.path));
            QVERIFY(entry.status != PluginManager::Status::Invalid);
        }
    }

    Q_SLOT void sourceServiceLeaseBlocksUnloadAndCommandsFollowPlugin()
    {
        auto& manager = _app.plugins();
        auto  lease   = manager.processors().sourceTools("codeflow");
        QVERIFY(lease);
        QString error;
        QVERIFY(!manager.setEnabled("PythonProcessor", false, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(lease->templateSource(1), Codeflow::templateSource(1));
        lease.reset();
        QVERIFY2(manager.setEnabled("PythonProcessor", false, &error), qPrintable(error));
        QVERIFY(!manager.processors().sourceTools("codeflow"));
        QVERIFY(!manager.processors().type("native.python-code"));
        QVERIFY(!_app.commands().find("Workspace.Codeflow"));
        QVERIFY2(manager.setEnabled("PythonProcessor", true, &error), qPrintable(error));
        QVERIFY(manager.processors().sourceTools("codeflow"));
        QVERIFY(_app.commands().find("Workspace.Codeflow"));
    }

    Q_SLOT void workspaceActionPublishesAndUpdatesManagedSource()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        QString    error;
        const Path workspacePath(temporary.filePath("Publication.termaster"));
        QVERIFY2(_app.createWorkspace(workspacePath, "Codeflow publication", &error), qPrintable(error));
        const auto cleanup = qScopeGuard([&] { _app.closeWorkspace(); });
        auto*      command = _app.commands().find("Workspace.Codeflow");
        QVERIFY(command);
        QVERIFY(!command->actions().isEmpty());
        auto* open = command->actions().first();
        QVERIFY(open->isEnabled());
        open->trigger();
        QPointer<SourceEditorDialog> editor = _app.mainWindow().findChild<SourceEditorDialog*>();
        QVERIFY(editor);
        QTRY_VERIFY(editor->isVisible());
        QAction* helpAction = nullptr;
        for (auto* action : editor->findChildren<QAction*>())
        {
            if (action->text() == "Help")
            {
                helpAction = action;
            }
        }
        QVERIFY(helpAction);
        helpAction->trigger();
        auto* help = _app.mainWindow().findChild<HelpBrowser*>("helpBrowser");
        QVERIFY(help);
        QTRY_COMPARE(help->currentTopic(), QString("processing.codeflow"));
        help->window()->hide();
        editor->activateWindow();
        auto* source = editor->findChild<QPlainTextEdit*>("sourceSource");
        auto* name   = editor->findChild<QLineEdit*>("sourceName");
        auto* file   = editor->findChild<QLineEdit*>("sourceFile");
        auto* status = editor->findChild<QLabel*>("sourceStatus");
        QVERIFY(source && name && file && status);
        QAction* apply = nullptr;
        for (auto* action : editor->findChildren<QAction*>())
        {
            if (action->shortcut() == QKeySequence("Ctrl+Shift+Return"))
            {
                apply = action;
                break;
            }
        }
        QVERIFY(apply);
        const auto initialCode = prefixProcessorSource(2);
        source->setPlainText(initialCode);
        name->setText("Published from workspace action");
        const auto managedPath = QDir::fromNativeSeparators(file->text());
        QVERIFY(managedPath.startsWith(QDir::fromNativeSeparators(workspacePath.toString()) + ".d/scripts/"));
        QVERIFY(!QFileInfo::exists(managedPath));
        apply->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(status->text().startsWith("Published catalog revision"), 10000);
        const auto definitions = _app.workspace()->processorDefinitions().values();
        QCOMPARE(definitions.size(), 1);
        const auto id = definitions.firstKey();
        QTRY_VERIFY(help->openTopic("processor." + id));
        QString article;
        for (auto* part : help->findChildren<QTextBrowser*>("helpNodeProse"))
        {
            article += part->toPlainText();
        }
        QVERIFY2(article.contains("Prepend UTF-8 text on Rx"), qPrintable(article));
        auto* parameters = help->findChild<QTreeWidget*>("helpNodeParameters");
        QVERIFY(parameters);
        QVERIFY(!parameters->findItems("Prefix", Qt::MatchExactly | Qt::MatchRecursive).isEmpty());
        QVERIFY(help->findChild<QWidget*>("helpNodeBlock")->accessibleDescription().contains("Wire"));
        QVERIFY(help->openTopic("processor.native.duplex-python-code"));
        QVERIFY(parameters->findItems("Prefix", Qt::MatchExactly | Qt::MatchRecursive).isEmpty());
        const auto initialDefinition = definitions.value(id).toMap();
        QCOMPARE(initialDefinition.value("name").toString(), QString("Published from workspace action"));
        QCOMPARE(editor->definition(), initialDefinition);
        const auto initialSource = initialDefinition.value("source").toMap();
        const auto storedPath    = initialSource.value("file").toString();
        QVERIFY(QDir::isRelativePath(storedPath));
        QCOMPARE(QDir(temporary.path()).absoluteFilePath(storedPath), managedPath);
        QFile saved(managedPath);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), initialCode.toUtf8());
        saved.close();
        QCOMPARE(initialSource.value("code").toString(), initialCode);

        // A second Apply uses the baseline accepted by the real App transaction callback.
        const auto updatedCode = initialCode + "\n# Second published revision\n";
        source->setPlainText(updatedCode);
        name->setText("Updated from workspace action");
        apply->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(status->text().startsWith("Published catalog revision")
                                     || status->text().startsWith("Partial save"),
                                 10000);
        QVERIFY2(status->text().startsWith("Published catalog revision"),
                 qPrintable(editor->findChild<QTextEdit*>("sourceDiagnostics")->toPlainText()));
        QCOMPARE(_app.workspace()->processorDefinitions().value(id).toMap().value("name").toString(),
                 QString("Updated from workspace action"));
        const auto updatedDefinition = _app.workspace()->processorDefinitions().value(id).toMap();
        QCOMPARE(_app.workspace()->processorDefinitions().values().size(), 1);
        QCOMPARE(updatedDefinition.value("id").toString(), id);
        const auto updatedSource = updatedDefinition.value("source").toMap();
        QCOMPARE(updatedSource.value("file").toString(), storedPath);
        QCOMPARE(updatedSource.value("code").toString(), updatedCode);
        QVERIFY(updatedSource.value("digest") != initialSource.value("digest"));
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), updatedCode.toUtf8());
        saved.close();

        QVERIFY2(_app.closeWorkspace(&error), qPrintable(error));
        QTRY_VERIFY(editor.isNull());
        QVERIFY2(_app.openWorkspace(workspacePath, &error), qPrintable(error));
        QCOMPARE(_app.workspace()->processorDefinitions().value(id).toMap(), updatedDefinition);
    }

    Q_SLOT void stopAndFaultPreserveConnection_data()
    {
        QTest::addColumn<bool>("fault");
        QTest::addColumn<QString>("executionMode");
        QTest::newRow("process-explicit-stop") << false << QString("process");
        QTest::newRow("process-python-exception") << true << QString("process");
#ifdef TERMASTER_PYTHON_EMBEDDED_TESTS
        QTest::newRow("embedded-explicit-stop") << false << QString("embedded");
        QTest::newRow("embedded-python-exception") << true << QString("embedded");
#endif
    }

    Q_SLOT void stopAndFaultPreserveConnection()
    {
        QFETCH(bool, fault);
        QFETCH(QString, executionMode);
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        QString    error;
        const auto plugin = QDir(_app.plugins().directory())
                                .filePath(QFileInfo(TERMASTER_SOCKET_PLUGIN_FILE).fileName());
        QVERIFY(QDir().mkpath(_app.plugins().directory()));
        QVERIFY(QFile::copy(TERMASTER_SOCKET_PLUGIN_FILE, plugin));
        const auto cleanup = qScopeGuard([&] {
            _app.closeWorkspace();
            _app.plugins().setEnabled("SocketTerminal", false);
            QFile::remove(plugin);
            _app.plugins().rescan();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        });
        QVERIFY2(_app.plugins().rescan(&error), qPrintable(error));
        QVERIFY2(_app.plugins().setEnabled("SocketTerminal", true, &error), qPrintable(error));
        QVERIFY2(_app.createWorkspace(Path(temporary.filePath("Codeflow.termaster")), "Codeflow acceptance", &error),
                 qPrintable(error));
        QVERIFY2(_app.createSession("Codeflow acceptance", &error), qPrintable(error));

        auto code = prefixProcessorSource(2);
        code.replace(
            "return self.prefix.encode(\"utf-8\") + data",
            "if data == b'FAULT':\n            raise RuntimeError('Synthetic Codeflow failure')\n        return self.prefix.encode('utf-8') + data.hex().encode('ascii')");
        code.replace("return data\n", "return self.prefix.encode('utf-8') + data\n");
        const QVariantMap source {
            {         "code",                      code},
            {       "python", Codeflow::defaultPython()},
            {"executionMode",             executionMode}
        };
        std::pair<QVariantMap, QString> checked;
        std::unique_ptr<QThread>        inspection(
            QThread::create([&] { checked.first = Codeflow::inspect(source, &checked.second); }));
        inspection->start();
        QVERIFY(inspection->wait(10000));
        QVERIFY2(checked.second.isEmpty(), qPrintable(checked.second));
        QVERIFY(!checked.first.isEmpty());
        const QString definitionId = "acceptance.python";
        QVERIFY2(_app.workspace()->setProcessorDefinition(definitionId,
                                                          Codeflow::definition(definitionId,
                                                                               "Acceptance Python",
                                                                               source,
                                                                               checked.first),
                                                          &error),
                 qPrintable(error));

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QVariantMap processing {
            {    "mode",                                                "lineflow"                        },
            {"lineflow",
             QVariantMap {{"type", definitionId}, {"configuration", QVariantMap {{"prefix", "Checked:"}}}}}
        };
        QVERIFY2(_app.createTerminal("socket",
                                     {
                                         { "transport",
                                          QVariantMap {{"protocol", "TCP"},
                                          {"host", "127.0.0.1"},
                                          {"port", int(server.serverPort())}}             },
                                         {"processing",                         processing}
        },
                                     "Python loopback",
                                     &error),
                 qPrintable(error));
        _app.mainWindow().activateWindow();
        QTRY_COMPARE(QApplication::activeWindow(), &_app.mainWindow());
        auto& host        = _app.pluginHost();
        auto& controller  = static_cast<TerminalController&>(host);
        auto* device      = host.selectedDevice("socket");
        auto* display     = _app.mainWindow().findChild<TerminalDisplay*>("terminalDisplay");
        auto* diagnostics = _app.mainWindow().findChild<QLabel*>("processingDiagnostics");
        QVERIFY(device);
        QVERIFY(display);
        if (!diagnostics)
        {
            for (auto* widget : QApplication::allWidgets())
            {
                if (widget->objectName() == "processingDiagnostics")
                {
                    diagnostics = qobject_cast<QLabel*>(widget);
                    break;
                }
            }
        }
        QVERIFY(diagnostics);
        diagnostics->parentWidget()->show();
        host.connectSelectedTerminal();
        QTRY_COMPARE(device->state(), SerialDevice::State::Open);
        QTRY_VERIFY(server.hasPendingConnections());
        std::unique_ptr<QTcpSocket> peer(server.nextPendingConnection());
        QByteArray                  outbound;
        connect(peer.get(), &QIODevice::readyRead, this, [&] { outbound += peer->readAll(); });

        // Binary input reaches Python unchanged; its hexadecimal result is observable on screen.
        const QByteArray binary = QByteArray::fromHex("4100ff42");
        QCOMPARE(peer->write(binary), binary.size());
        QTRY_VERIFY(display->text().contains("Checked:4100ff42"));
        display->outputBytes(binary, TerminalDisplay::OutputKind::Reply, {});
        QTRY_COMPARE(outbound, QByteArray("Checked:") + binary);
        outbound.clear();
        if (fault)
        {
            QCOMPARE(peer->write("FAULT"), qint64(5));
            QTRY_VERIFY(diagnostics->text().contains("Rx: Failed"));
            QVERIFY(!diagnostics->toolTip().contains("Synthetic Codeflow failure"));
            QVERIFY(!diagnostics->text().contains("Synthetic Codeflow failure"));
        }
        else
        {
            QVERIFY2(controller.controlProcessing(definitionId, false, &error), qPrintable(error));
            QTRY_VERIFY(diagnostics->toolTip().contains("Processing stopped"));
            QVERIFY(diagnostics->text().contains("Rx: Stopped"));
        }
        auto* status = _app.mainWindow().findChild<QPushButton*>("processingFault");
        QVERIFY(status);
        QTRY_VERIFY(!status->isHidden());
        QTRY_VERIFY(status->text().contains(fault ? "fault" : "stopped"));
        const auto capture = qEnvironmentVariable("TERMASTER_CODEFLOW_STATUS_CAPTURE");
        if (!capture.isEmpty())
        {
            QVERIFY(status->grab().save(QDir(capture).filePath(QString(QTest::currentDataTag()) + ".png")));
        }
        QCOMPARE(device->state(), SerialDevice::State::Open);
        QVERIFY(host.connectionRequested("socket"));
        QCOMPARE(peer->state(), QAbstractSocket::ConnectedState);
        QVERIFY(!server.hasPendingConnections());

        // Restart replaces processing while retaining the same transport and saved selection.
        QVERIFY2(controller.controlProcessing(definitionId, true, &error), qPrintable(error));
        QTRY_VERIFY(status->isHidden());
        display->clear();
        QCOMPARE(peer->write(binary), binary.size());
        QTRY_VERIFY(display->text().contains("Checked:4100ff42"));
        display->outputBytes(binary, TerminalDisplay::OutputKind::Reply, {});
        QTRY_COMPARE(outbound, QByteArray("Checked:") + binary);
        QCOMPARE(device->state(), SerialDevice::State::Open);
        QCOMPARE(peer->state(), QAbstractSocket::ConnectedState);
        QVERIFY(!server.hasPendingConnections());
        QCOMPARE(controller.selectedSettings().value("processing").toMap(), processing);
        QCOMPARE(_app.workspace()
                     ->processorDefinitions()
                     .value(definitionId)
                     .toMap()
                     .value("source")
                     .toMap()
                     .value("executionMode")
                     .toString(),
                 executionMode);
        QVERIFY2(_app.saveSession(&error), qPrintable(error));
        host.disconnectSelectedTerminal();
        QTRY_COMPARE(device->state(), SerialDevice::State::Closed);
    }
    Q_SLOT void usedPythonRuntimeCanUnloadAndReload()
    {
        QString error;
        // Registry retirements are queued after the worker acknowledges cancellation.
        QTRY_VERIFY_WITH_TIMEOUT(_app.plugins().processors().canRemoveOwner("PythonProcessor", &error), 5000);
        QVERIFY2(_app.plugins().setEnabled("PythonProcessor", false, &error), qPrintable(error));
        QVERIFY(!_app.plugins().processors().sourceTools("codeflow"));
        QVERIFY2(_app.plugins().setEnabled("PythonProcessor", true, &error), qPrintable(error));
        QVERIFY(_app.plugins().processors().sourceTools("codeflow"));
    }
};

int main(int argc, char* argv[])
{
    QTemporaryDir temporary;
    if (!temporary.isValid())
    {
        return 1;
    }
    App::Options options;
    options.dataDirectory    = temporary.filePath("data");
    options.pluginsDirectory = temporary.filePath("plugins");
    App              app(argc, argv, options);
    CodeflowAppTests tests(app);
    int              result = 1;
    QTimer::singleShot(0, &app, [&] {
        result = QTest::qExec(&tests, argc, argv);
        app.quit();
    });
    const int loopResult = app.run();
    return loopResult == 0 ? result : loopResult;
}

#include "CodeflowAppTests.moc"
