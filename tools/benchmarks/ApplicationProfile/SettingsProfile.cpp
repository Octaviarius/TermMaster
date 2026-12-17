#include "../../tests/SettingsVariantFixture.h"
#include "Gui/Settings/SettingsDialog.h"
#include "Gui/Terminal/TerminalController.h"
#include "ProfileTrace.h"

#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMainWindow>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <Termaster/App/App.h>
#include <Termaster/Core/CommandRegistry.h>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <Termaster/Core/Path.h>
#include <Termaster/Core/Plugin/PluginManager.h>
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

    QJsonArray run(int rounds, int offset, bool navigationOnly)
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
        if (!navigationOnly)
        {
            _scope = "Extra";
            _round = 0;
            _extras();
        }
        return _rows;
    }

protected:
    bool eventFilter(QObject* object, QEvent* event) override
    {
        if (_watching && event->type() == QEvent::Paint && object->isWidgetType())
        {
            const auto* window = static_cast<QWidget*>(object)->window();
            if (_popup ? window == _popup && window->isVisible() :
                         window->objectName() == "settingsDialog" || window->windowType() == Qt::Popup)
            {
                _painted = true;
            }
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
    QWidget*   _popup    = nullptr;

    template <typename Action>
    void _measure(const QString& stage, Action action, bool paint = true, QComboBox* pending = nullptr)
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
        while (paint && !_painted && timer.elapsed() < 1500)
        {
            QCoreApplication::processEvents();
        }
        const auto total = timer.nsecsElapsed();
        _watching        = false;
        drain();
        while (pending && !pending->isEnabled() && timer.elapsed() < 5000)
        {
            QCoreApplication::processEvents();
        }
        require(!pending || pending->isEnabled(), "Filter did not finish");
        if (pending)
        {
            drain();
        }
        const auto settled = timer.nsecsElapsed();
        require(!paint || _painted, "Missing settings paint for " + _scope + "/" + stage);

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
            {"settled", settled / 1e6},
            {  "trace",         trace}
        });
    }

    void _extras()
    {
        _app.commands().find("Application.Settings")->actions().first()->trigger();
        drain();
        QPointer<SettingsDialog> dialog = _app.mainWindow().findChild<SettingsDialog*>("settingsDialog");
        require(dialog, "Missing application settings");
        auto* search = dialog->findChild<QLineEdit*>("settingsSearch");
        _measure("unvisited", [&] { search->setText("appearance/fontFamily"); });
        require(dialog->currentPage() == "terminal.fontColors", "Search did not open text settings");
        search->clear();
        if (dialog->currentPage() != "terminal.fontColors")
        {
            require(dialog->selectPage("terminal.fontColors"), "Missing text settings after clear");
        }
        dialog->activateWindow();
        drain();
        auto* families = dialog->findChild<QComboBox*>("settingsFontFamily");
        auto* filter   = dialog->findChild<QComboBox*>("settingsFontFilter");
        require(families && filter, "Missing font selectors");
        require(families->isVisible() && families->isEnabled(), "Font selector unavailable");
        families->setFocus();
        drain();
        const auto selected = families->currentText();
        for (const auto& step : QStringList {"firstPopup", "secondPopup"})
        {
            // The dialog may repaint before the native combo animation completes.
            _popup = families->view()->window();
            _measure(step, [&] { families->showPopup(); });
            _popup = nullptr;
            require(families->view()->isVisible() && families->count() > 1,
                    step
                        + QString(" missing font choices (popup %1, count %2)")
                              .arg(families->view()->isVisible())
                              .arg(families->count()));
            families->hidePopup();
            drain();
        }
        for (const int index : {1, 2, 0})
        {
            _measure("filter" + QString::number(index), [&] { filter->setCurrentIndex(index); }, true, families);
            require(families->currentText() == selected, "Filter changed the selection");
        }
        auto* model = dialog->pageModel("terminal.fontColors");
        _measure("edit", [&] { model->setValue("fontSize", 17.0); });
        require(model->isDirty(), "Draft edit lost");
        _measure("reset", [&] { model->removeValue("fontSize"); });
        require(!model->isDirty(), "Draft reset failed");
        model->setValue("fontSize", 17.0);
        auto* apply = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply);
        _measure("apply", [&] { apply->click(); });
        require(!model->isDirty() && _app.settings().value("settings/appearance/fontSize").toDouble() == 17,
                "Apply failed");
        _measure("close", [&] { dialog->reject(); }, false);
        require(!dialog, "Retained application dialog");

        static_cast<TerminalController&>(_app.pluginHost()).showSelectedTerminalSettings();
        drain();
        for (auto* widget : QApplication::topLevelWidgets())
        {
            if (widget->isVisible() && widget->objectName() == "settingsDialog")
            {
                dialog = qobject_cast<SettingsDialog*>(widget);
            }
        }
        require(dialog && dialog->selectPage("connections.general"), "Missing connection selector");
        drain();
        for (const auto& type : QStringList {"console", "socket", "serial"})
        {
            _measure("variant/" + type, [&] { dialog->pageModel("connections.general")->setValue("type", type); });
            require(dialog->pageModel("connections.general")->value("type").toString() == type,
                    "Wrong connection type");
        }
        _measure("cancel", [&] { dialog->reject(); }, false);
        require(!dialog, "Retained terminal dialog");

        Settings           local(QString {});
        auto               schema = std::make_shared<SettingsSchema>(settingsVariantFixture());
        SettingsFormModel  draft(schema, local.node(""));
        SettingsFormWidget form(draft, _app.settingsWidgets());
        form.setObjectName("settingsDialog");
        form.show();
        for (const auto& mode : QStringList {"varint", "fixed"})
        {
            _measure("branch/" + mode, [&] { draft.setValue("encoding", mode); });
            require(form.visibleFields().contains(mode == "fixed" ? "width" : "maxBytes"), "Wrong active branch");
        }
    }

    void _exercise()
    {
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
        require(dialog
                    && dialog->currentPage()
                           == (terminal                ? "connections.serial" :
                               _scope == "Application" ? "interface.toolbars" :
                                                         "terminal.fontColors"),
                "Wrong initial page");
        require(dialog->findChild<SettingsFormWidget*>() != nullptr, "Missing initial form");
        auto row       = _rows.last().toObject();
        row["widgets"] = dialog->findChildren<QWidget*>().size();
        row["forms"]   = dialog->findChildren<SettingsFormWidget*>().size();
        row["models"]  = dialog->findChildren<SettingsFormModel*>().size();
        row["editors"] = dialog->findChildren<SettingsFieldEditor*>().size();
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
                const QMap<QString, QString> mapped {
                    {  "terminal",   "terminal.fontColors"},
                    {   "display",   "terminal.fontColors"},
                    {"connection",    "connections.serial"},
                    {    "serial",    "connections.serial"},
                    {   "logging",   "environment.logging"},
                    { "shortcuts", "environment.shortcuts"},
                    {"appearance",    "interface.toolbars"}
                };
                const auto id = mapped.value(page);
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

        search->clear();
        drain();
        QStringList additional {"terminal.screen", "terminal.input"};
        if (terminal)
        {
            additional.append("processing.lineflow");
        }
        const bool monitoring = qEnvironmentVariableIsSet("TERMASTER_PROFILE_MONITOR")
                             && (terminal || _scope == "Workspace");
        if (monitoring)
        {
            additional.append("acme.monitor.capture");
        }
        for (int pass = 0; pass < 2; ++pass)
        {
            for (const auto& id : additional)
            {
                require(dialog->currentPage() != id, "Already selected " + id);
                bool selected = false;
                _measure((pass ? "repeatExtra/" : "extra/") + id, [&] { selected = dialog->selectPage(id); });
                require(selected && dialog->currentPage() == id, "Failed to select " + id);
            }
        }
        require(bool(dialog->pageModel("acme.monitor.capture")) == monitoring, "Unexpected Monitoring visibility");
        dialog->reject();
        drain();
        require(!dialog, "Dialog was not destroyed");
    }
};
} // namespace

int main(int argc, char** argv)
{
    const bool navigationOnly = argc == 6 && QByteArray(argv[5]) == "--navigation-only";
    if (argc != 5 && !navigationOnly)
    {
        fprintf(stderr, "Usage: SettingsProfile plugins output.json rounds offset [--navigation-only]\n");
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
            if (qEnvironmentVariableIsSet("TERMASTER_PROFILE_MONITOR"))
            {
                require(app.plugins().setEnabled("acme.monitor", true, &error), error);
            }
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
            const auto rows  = probe.run(rounds, offset, navigationOnly);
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
