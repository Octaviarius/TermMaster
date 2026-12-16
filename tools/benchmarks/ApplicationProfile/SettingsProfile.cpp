#include "Gui/Settings/SettingsDialog.h"
#include "Gui/Terminal/TerminalController.h"
#include "ProfileTrace.h"

#include <QAction>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMainWindow>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <Termaster/App/App.h>
#include <Termaster/Core/CommandRegistry.h>
#include <Termaster/Core/Path.h>
#include <cstdio>
#include <stdexcept>

namespace
{
void require(bool ok, const QString& message)
{
    if (!ok)
    {
        throw std::runtime_error(message.toStdString());
    }
}

void drain()
{
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    for (int i = 0; i < 4; ++i)
    {
        QCoreApplication::processEvents();
    }
}

/** Measure through the return of the event dispatch containing the first settings paint. */
class Probe final : public QObject
{
public:
    explicit Probe(App& app) : _app(app)
    {
        app.installEventFilter(this);
    }

    QJsonArray run(int rounds, int offset)
    {
        const QStringList scopes {"Application", "Workspace", "Session", "Terminal"};
        for (_round = 0; _round < rounds; ++_round)
        {
            for (int i = 0; i < scopes.size(); ++i)
            {
                _scope = scopes.at((i + offset) % scopes.size());
                _exercise();
            }
        }
        return _rows;
    }

protected:
    bool eventFilter(QObject* object, QEvent* event) override
    {
        if (_watching && event->type() == QEvent::Paint && object->isWidgetType()
            && static_cast<QWidget*>(object)->window()->objectName() == "settingsDialog")
        {
            _painted = true;
        }
        return false;
    }

private:
    App&       _app;
    QJsonArray _rows;
    QString    _scope;
    int        _round    = 0;
    bool       _painted  = false;
    bool       _watching = false;

    template <typename Action>
    void _measure(const QString& stage, Action action)
    {
        drain();
        auto& records = ApplicationProfileTrace::store().records;
        records.clear();
        _painted  = false;
        _watching = true;
        QElapsedTimer timer;
        timer.start();
        action();
        const auto handler = timer.nsecsElapsed();
        while (!_painted && timer.elapsed() < 1500)
        {
            QCoreApplication::processEvents();
        }
        const auto total = timer.nsecsElapsed();
        _watching        = false;
        require(_painted, "Missing settings paint for " + _scope + "/" + stage);

        QJsonObject trace;
        for (const auto& [name, record] : records)
        {
            trace[QString::fromStdString(name)] = QJsonArray {double(record.calls),
                                                              record.inclusiveMs,
                                                              record.exclusiveMs};
        }
        _rows.append(QJsonObject {
            {  "round",        _round},
            {  "scope",        _scope},
            {  "stage",         stage},
            {"handler", handler / 1e6},
            {  "total",   total / 1e6},
            {  "trace",         trace}
        });
    }

    void _exercise()
    {
        const auto prefix   = _scope.toLower();
        const bool terminal = _scope == "Terminal";
        auto*      command  = _app.commands().find(_scope + ".Settings");
        require(terminal || (command && !command->actions().isEmpty()), "Missing settings command");
        auto* action     = terminal ? nullptr : command->actions().first();
        auto& controller = static_cast<TerminalController&>(_app.pluginHost());
        _measure("open", [&] {
            if (terminal)
            {
                controller.showSelectedTerminalSettings();
            }
            else
            {
                action->trigger();
            }
        });

        QPointer<SettingsDialog> dialog;
        for (auto* widget : QApplication::topLevelWidgets())
        {
            if (widget->isVisible() && widget->objectName() == "settingsDialog")
            {
                dialog = qobject_cast<SettingsDialog*>(widget);
            }
        }
        require(dialog, "Missing dialog");
        auto row       = _rows.last().toObject();
        row["widgets"] = dialog->findChildren<QWidget*>().size();
        row["width"]   = dialog->width();
        row["height"]  = dialog->height();
        row["scale"]   = dialog->devicePixelRatioF();
        _rows.replace(_rows.size() - 1, row);

        const QStringList pages = terminal ? QStringList {"display", "connection"} :
                                  _scope == "Application" ?
                                             QStringList {"terminal", "serial", "logging", "shortcuts", "appearance"} :
                                             QStringList {"serial", "terminal"};
        for (int pass = 0; pass < 2; ++pass)
        {
            for (const auto& page : pages)
            {
                const auto id = prefix + "." + page;
                require(dialog->currentPage() != id, "Already selected " + id);
                bool selected = false;
                _measure((pass ? "again/" : "page/") + page, [&] { selected = dialog->selectPage(id); });
                require(selected && dialog->currentPage() == id, "Failed to select " + id);
            }
        }

        auto* search = dialog->findChild<QLineEdit*>("settingsSearch");
        require(search, "Missing search box");
        search->setFocus();
        for (const auto& word : QStringList {"font", "baud"})
        {
            for (const auto letter : word)
            {
                _measure("type/" + search->text() + letter, [&] { search->insert(QString(letter)); });
            }
            require(search->text() == word && !dialog->currentPage().isEmpty(), "Missing search results for " + word);
            _measure("clear/" + word, [&] { search->clear(); });
        }
        _measure("paste/font", [&] { search->setText("font"); });
        require(!dialog->currentPage().isEmpty(), "No matching page");
        _measure("noMatch", [&] { search->setText("zzzz-nothing"); });
        require(dialog->currentPage().isEmpty(), "Unexpected search match");
        dialog->reject();
        drain();
        require(!dialog, "Dialog was not destroyed");
    }
};
} // namespace

int main(int argc, char** argv)
{
    if (argc != 5)
    {
        fprintf(stderr, "Usage: SettingsProfile plugins output.json rounds offset\n");
        return 2;
    }
    const auto    plugins = QString::fromLocal8Bit(argv[1]);
    const auto    output  = QString::fromLocal8Bit(argv[2]);
    const auto    rounds  = QByteArray(argv[3]).toInt();
    const auto    offset  = QByteArray(argv[4]).toInt();
    QTemporaryDir directory;
    if (!directory.isValid() || rounds < 1 || rounds > 100 || offset < 0 || offset > 3)
    {
        return 2;
    }

    App app(argc, argv, {directory.filePath("data"), plugins});
    QTimer::singleShot(0, &app, [&] {
        try
        {
            QString error;
            require(app.createWorkspace(Path(directory.filePath("Profile.termaster")), "Profile", &error), error);
            require(app.createSession("Synthetic", &error), error);
            require(app.createTerminal("serial",
                                       {
                                           {"transport", QVariantMap {{"portName", "COM999"}}}
            },
                                       "Disconnected",
                                       &error),
                    error);
            drain();
            Probe      probe(app);
            const auto rows  = probe.run(rounds, offset);
            const auto bytes = QJsonDocument(QJsonObject {
                                                 {"platform", app.platformName()},
                                                 {    "rows",               rows}
            })
                                   .toJson();
            QFile      file(output);
            require(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "Cannot write report");
            app.exit(0);
        }
        catch (const std::exception& exception)
        {
            fprintf(stderr, "Settings profile failed: %s\n", exception.what());
            app.exit(1);
        }
    });
    return app.run();
}
