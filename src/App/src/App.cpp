#include "ApplicationElevation.h"
#include "Gui/Help/HelpController.h"
#include "Gui/Help/ThirdPartyDialog.h"
#include "Gui/Main/EditActions.h"
#include "Gui/Main/MainWindow.h"
#include "Gui/Main/MenuLayouts.h"
#include "Gui/Processing/LineflowEditorDialog.h"
#include "Gui/Processing/ProcessorFavorites.h"
#include "Gui/Processing/SourceEditorDialog.h"
#include "Gui/Session/SessionPicker.h"
#include "Gui/Settings/ActionLayoutPage.h"
#include "Gui/Settings/FavoritesEditor.h"
#include "Gui/Settings/InterfaceTheme.h"
#include "Gui/Settings/LoggingTagsEditor.h"
#include "Gui/Settings/ProcessorFavoritesEditor.h"
#include "Gui/Settings/SettingsDialog.h"
#include "Gui/Settings/SettingsPages.h"
#include "Gui/Settings/ShortcutEditor.h"
#include "Gui/Terminal/TerminalController.h"
#include "Gui/Terminal/TerminalProcessingPanel.h"
#include "Processing/WorkspaceProcessingEdit.h"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QCache>
#include <QCloseEvent>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QIcon>
#include <QInputDialog>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMap>
#include <QMessageBox>
#include <QPointer>
#include <QScopedValueRollback>
#include <QSet>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QStyleHints>
#include <QTimer>
#include <QUuid>
#include <QWheelEvent>
#include <Termaster/App/App.h>
#include <Termaster/Core/ActionLayouts.h>
#include <Termaster/Core/ApplicationPaths.h>
#include <Termaster/Core/CommandRegistry.h>
#include <Termaster/Core/CommandShortcuts.h>
#include <Termaster/Core/Gui/Action/MenuActionContainer.h>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/Plugin/PluginManagerGui.h>
#include <Termaster/Core/Gui/Settings/SettingsFormModel.h>
#include <Termaster/Core/Gui/Settings/SettingsWidgetRegistry.h>
#include <Termaster/Core/Logging/Logging.h>
#include <Termaster/Core/NumberedName.h>
#include <Termaster/Core/Plugin/PluginManager.h>
#include <Termaster/Core/Processing/NativeProcessors.h>
#include <Termaster/Core/Processing/ProcessorRegistry.h>
#include <Termaster/Core/SaveQueue.h>
#include <Termaster/Core/Session.h>
#include <Termaster/Core/Settings.h>
#include <Termaster/Core/SettingsOverlay.h>
#include <Termaster/Core/SettingsSchema.h>
#include <Termaster/Core/Version.h>
#include <Termaster/Core/Workspace.h>
#include <array>
#include <exception>

namespace
{
struct SessionLabel
{
    QByteArray digest;
    QString    name;
};

using SessionLabels = QCache<QString, SessionLabel>;

std::optional<QString> sessionLabel(Workspace&     workspace,
                                    SessionLabels& cache,
                                    const QString& id,
                                    const Path&    directory,
                                    QString*       error)
{
    const auto path = directory.join("session.yaml").toString();
    const auto key  = id + "/" + path;
    QByteArray digest;
    // Cache labels only for small regular manifests. A timestamp alone misses
    // same-size edits on filesystems with coarse modification times.
    const QFileInfo info(path);
    if (info.isFile() && !info.isSymLink() && !info.isJunction())
    {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly))
        {
            constexpr int limit = 64 * 1024;
            const auto    bytes = file.read(limit + 1);
            if (file.error() == QFileDevice::NoError && bytes.size() <= limit)
            {
                digest = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
                if (const auto* cached = cache.object(key); cached && cached->digest == digest)
                {
                    return cached->name;
                }
            }
        }
    }

    Session session(directory, workspace.settings());
    if (!session.load(error))
    {
        return std::nullopt;
    }
    if (session.id() != id)
    {
        if (error)
        {
            *error = QObject::tr("Session document ID does not match its catalog entry: %1").arg(id);
        }
        return std::nullopt;
    }
    QFile verified(path);
    if (!digest.isEmpty() && verified.open(QIODevice::ReadOnly)
        && QCryptographicHash::hash(verified.read(65537), QCryptographicHash::Sha256) == digest
        && verified.error() == QFileDevice::NoError && session.diskUnchanged())
    {
        cache.insert(key, new SessionLabel {digest, session.name()});
    }
    return session.name();
}

std::optional<QString> nextSessionName(Workspace& workspace, SessionLabels& cache, QString* error)
{
    QSet<QString> occupied;
    const auto    entries = workspace.sessionDirectories(error);
    if (entries.size() != workspace.sessions().values().size())
    {
        return std::nullopt;
    }
    for (auto entry = entries.cbegin(); entry != entries.cend(); ++entry)
    {
        const auto label = sessionLabel(workspace, cache, entry.key(), entry.value(), error);
        if (!label)
        {
            return std::nullopt;
        }
        occupied.insert(*label);
    }
    return numberedName("Session", occupied);
}

/** Keep page writes private until all layout targets validate and the settings file commits. */
class InterfaceDraft
{
public:
    InterfaceDraft(Settings& settings, ActionLayouts& layouts) : _settings(settings), _layouts(layouts)
    {
        auto paths = ActionLayoutPage::targets();
        for (const auto& target : paths)
        {
            _targets.insert(ActionLayoutPage::path(target), target);
        }
        _targets.insert("ui/toolbarVisible", {});
        for (auto it = _targets.cbegin(); it != _targets.cend(); ++it)
        {
            const auto value = _settings.node("settings").value(it.key());
            if (!value.isValid())
            {
                continue;
            }
            _original.insert(it.key(), value);
            _draft.setValue(it.key(), value);
        }
    }

    Settings::Node node()
    {
        return _draft.node("");
    }

    bool persist(SaveQueue& saves, QString* error)
    {
        auto        live = _settings.node("settings");
        QVariantMap edits;
        QVariantMap restore;
        QStringList removed;
        QStringList newlyAdded;
        for (auto it = _targets.cbegin(); it != _targets.cend(); ++it)
        {
            const auto key  = it.key();
            const auto next = _draft.value(key);
            const auto old  = _original.value(key);
            if (old == next)
            {
                continue;
            }
            if (live.value(key) != old)
            {
                if (error)
                {
                    *error = QObject::tr("Layout changed outside this window. Reopen settings for %1.").arg(key);
                }
                return false;
            }
            if (!it.value().isEmpty())
            {
                const auto cause = _layouts.validate(it.value(), next);
                if (!cause.isEmpty())
                {
                    if (error)
                    {
                        *error = it.value() + ": " + cause;
                    }
                    return false;
                }
            }
            if (old.isValid())
            {
                restore.insert(key, old);
            }
            else
            {
                newlyAdded.append(key);
            }
            if (!next.isValid() || (!it.value().isEmpty() && next.toMap().isEmpty()))
            {
                removed.append(key);
            }
            else
            {
                edits.insert(key, next);
            }
        }
        if (edits.isEmpty() && removed.isEmpty())
        {
            return _settings.syncAsync(saves, error);
        }
        if (!live.applyValues(edits, removed, error))
        {
            return false;
        }
        if (!_settings.sync(error))
        {
            QString reason;
            if (!live.applyValues(restore, newlyAdded, &reason) && error)
            {
                *error += " " + reason;
            }
            return false;
        }
        for (const auto& key : removed)
        {
            _original.remove(key);
            _draft.remove(key);
        }
        _original.insert(edits);
        return true;
    }

private:
    Settings&              _settings;
    ActionLayouts&         _layouts;
    Settings               _draft {QString {}};
    QMap<QString, QString> _targets;
    QVariantMap            _original;
};

Q_LOGGING_CATEGORY(appLifecycleLog, "termaster.app")
Q_LOGGING_CATEGORY(appWorkspaceLog, "termaster.app.workspace")
Q_LOGGING_CATEGORY(appSessionLog, "termaster.app.session")
Q_LOGGING_CATEGORY(appSettingsTrace, "termaster.app.settings.trace", QtInfoMsg)
Q_LOGGING_CATEGORY(appWorkspaceTrace, "termaster.app.workspace.trace", QtInfoMsg)
Q_LOGGING_CATEGORY(appSessionTrace, "termaster.app.session.trace", QtInfoMsg)
} // namespace

struct App::Data
{
    bool                                                  customPalette = false;
    const QString                                         defaultStyle  = QApplication::style()->name();
    SaveQueue                                             saves;
    SessionLabels                                         labels {512};
    ApplicationPaths                                      paths;
    Logging                                               logging;
    Settings                                              defaults {QString {}};
    Settings                                              settings;
    SettingsOverlay                                       configuration {defaults.node(""), settings.node("settings")};
    Settings                                              pluginSettings;
    std::unique_ptr<Workspace>                            workspace;
    std::unique_ptr<Session>                              session;
    CommandRegistry                                       commands;
    ActionLayouts                                         layouts {commands};
    QVariantMap                                           committedLayouts;
    std::unique_ptr<MenuLayouts>                          menuLayouts;
    CommandShortcuts                                      shortcuts {&commands};
    SettingsWidgetRegistry                                settingsWidgets;
    QHash<QString, std::shared_ptr<const SettingsSchema>> schemas;
    std::unique_ptr<ProcessorFavorites>                   processorFavorites;
    std::unique_ptr<MainWindow>                           window;
    std::unique_ptr<TerminalController>                   terminals;
    std::unique_ptr<EditActions>                          editing;
    QPointer<QDialog>                                     pluginWindow;
    std::unique_ptr<HelpController>                       help;
    QPointer<ThirdPartyDialog>                            thirdPartyWindow;
    QPointer<LineflowEditorDialog>                        lineflowWindow;
    QPointer<QAction>                                     lineflowAction;
    QMap<QString, QPointer<QAction>>                      sourceActions;
    QMap<QString, QPointer<SourceEditorDialog>>           sourceWindows;
    QPointer<SettingsDialog>                              settingsWindow;
    QPointer<SettingsDialog>                              appearancePreview;
    QMap<SettingsContext, QPointer<SettingsDialog>>       settingsWindows;
    QPointer<QAction>                                     createSessionAction;
    QPointer<QAction>                                     openSessionAction;
    QPointer<QAction>                                     saveSessionAction;
    QPointer<QAction>                                     closeSessionAction;
    QPointer<QAction>                                     renameSessionAction;
    QPointer<QAction>                                     workspaceSettingsAction;
    QPointer<QAction>                                     sessionSettingsAction;
    QPointer<QAction>                                     saveAction;
    QPointer<QAction>                                     closeAction;
    QPointer<QAction>                                     toolbarAction;
    QPointer<QAction>                                     fullScreenAction;
    std::array<QPointer<QAction>, 10>                     recentWorkspaces;
    std::array<QPointer<QAction>, 10>                     recentSessions;
    bool                                                  closePending = false;
    bool                                                  closeReady   = false;
    bool                                                  shuttingDown = false;
    QString                                               saveFailure;
    bool                                                  settingsLoaded        = false;
    bool                                                  applyingConfiguration = false;
    // Shutdown may still use commands, views, workspace and settings.
    PluginManager plugins;

    explicit Data(const Options& options) :
        paths(_paths(options)), logging(paths.logsDirectory()),
        settings(paths.configFile("application"), {"termaster.application", "Termaster application settings"}),
        pluginSettings(paths.configFile("plugins"), {"termaster.plugins", "Plugin activation preferences"}),
        window(std::make_unique<MainWindow>()), plugins(pluginSettings, paths.pluginsDirectory().toString())
    {

        defaults.applyValues(
            {
                {     "appearance/fontFamily", QFontDatabase::systemFont(QFontDatabase::FixedFont).family()},
                {       "appearance/fontSize",                                                           12},
                {     "appearance/foreground",                                                    "#e5e7eb"},
                {     "appearance/background",                                                    "#15191f"},
                {"appearance/scrollbackLines",                                                        10000},
                {      "appearance/wrapLines",                                                         true},
                {           "input/localEcho",                                                        false},
                {         "ui/toolbarVisible",                                                        false}
        },
            {});
    }

    std::shared_ptr<const SettingsSchema> schema(const QString& resource)
    {
        // Embedded YAML is language independent. Translated page strings belong to each dialog.
        if (const auto cached = schemas.value(resource))
        {
            return cached;
        }
        QFile file(":/Termaster/App/" + resource);
        if (!file.open(QIODevice::ReadOnly))
        {
            throw std::runtime_error(file.errorString().toStdString());
        }
        auto compiled = std::make_shared<SettingsSchema>(file.readAll());
        schemas.insert(resource, compiled);
        return compiled;
    }

    SettingsOverlay applicationSettings()
    {
        return configuration;
    }

private:
    static ApplicationPaths _paths(const Options& options)
    {
        ApplicationPaths result;
        if (!options.dataDirectory.isEmpty())
        {
            result.setDataDirectory(Path(options.dataDirectory));
        }
        if (!options.pluginsDirectory.isEmpty())
        {
            result.setPluginsDirectory(Path(options.pluginsDirectory));
        }
        return result;
    }
};

App::App(int& argc, char** argv) : App(argc, argv, Options {})
{
}

App::App(int& argc, char** argv, const Options& options) : QApplication(argc, argv)
{
    setApplicationName("Termaster");
    setApplicationVersion(Version::shortVersion);
    Q_INIT_RESOURCE(appIcons);
    Q_INIT_RESOURCE(connectionStatusIcons);
    Q_INIT_RESOURCE(appSettingsSchema);
    Q_INIT_RESOURCE(thirdPartyNotices);
    setWindowIcon(QIcon(":/Termaster/App/ApplicationIcon.png"));

    _data = std::make_unique<Data>(options);
    _data->saves.setErrorHandler([this](const QString& error) {
        _data->saveFailure = error;
        qCWarning(appSettingsTrace).noquote() << error;
        _data->window->showMessage(error);
    });
    registerNativeProcessors(_data->plugins.processors(), "core.processing");
    SettingsPages::install(_data->plugins.settingsRegistry());
    _data->settingsWidgets.registerWidget("processorCatalog", [this](const SettingsSchema::Field&, QWidget* parent) {
        return new SettingsActionEditor(tr("Open Lineflow editor…"), [this] { _showLineflowEditor(); }, parent);
    });
    _data->settingsWidgets.registerWidget("processorFavorites", [this](const SettingsSchema::Field&, QWidget* parent) {
        return new ProcessorFavoritesEditor(_data->plugins.processors(), parent);
    });
    _data->settingsWidgets.registerWidget("pluginManager", [this](const SettingsSchema::Field&, QWidget* parent) {
        return new SettingsActionEditor(tr("Manage plugins…"), [this] { _showPluginManager(); }, parent);
    });
    _data->settingsWidgets.registerWidget("commandShortcuts", [this](const SettingsSchema::Field&, QWidget* parent) {
        return new ShortcutEditor(_data->commands, _data->shortcuts, parent);
    });
    _data->settingsWidgets.registerPageBody("actionLayoutPage",
                                            [this](const SettingsSchema::Field& field, QWidget* parent) {
                                                return new ActionLayoutPage(commands(), _data->layouts, field, parent);
                                            });
    _data->settingsWidgets.registerWidget("commandFavorites", [](const SettingsSchema::Field&, QWidget* parent) {
        return new FavoritesEditor(parent);
    });
    _data->settingsWidgets.registerWidget("loggingTags", [](const SettingsSchema::Field&, QWidget* parent) {
        return new LoggingTagsEditor(parent);
    });
    connect(&_data->shortcuts, &CommandShortcuts::diagnostic, _data->window.get(), [this](const QString& error) {
        _data->window->showMessage(error);
    });
    _setupActions();
    const auto layoutValue = [this](const QString& target) { return _data->committedLayouts.value(target); };
    _data->terminals       = std::make_unique<TerminalController>(
        *_data->window,
        commands(),
        _data->layouts,
        layoutValue,
        settingsWidgets(),
        [this] { return _data->workspace.get(); },
        [this] {
            if (_data->lineflowWindow)
            {
                _data->lineflowWindow->releaseEditors();
            }
            for (const auto& dialog : _data->sourceWindows)
            {
                if (dialog)
                {
                    dialog->releaseEditors();
                }
            }
            for (const auto& dialog : _data->settingsWindows)
            {
                if (dialog)
                {
                    for (auto* panel : dialog->findChildren<TerminalProcessingPanel*>())
                    {
                        panel->releaseEditors();
                    }
                }
            }
        },
        [this] { _showSettings(SettingsContext::Terminal); },
        this);
    const auto customize = [this](const QString& target) {
        _showSettings();
        if (auto* dialog = _data->settingsWindow.data())
        {
            if (auto* search = dialog->findChild<QLineEdit*>("settingsSearch"))
            {
                search->clear();
            }
            dialog->selectPage(target.startsWith("toolbar/") ? "interface.toolbars" :
                               target.startsWith("status/")  ? "interface.statusBars" :
                                                               "interface.menus");
            for (auto* page : dialog->findChildren<ActionLayoutPage*>())
            {
                page->selectTarget(target);
            }
        }
    };
    connect(_data->terminals.get(), &TerminalController::customizeRequested, this, customize);
    _data->menuLayouts = std::make_unique<MenuLayouts>(_data->layouts, commands());
    _data->menuLayouts->setCustomize(customize);
    _data->menuLayouts->bind(mainMenu(), layoutValue);
    connect(_data->terminals.get(),
            &TerminalController::secondaryMenuCreated,
            _data->menuLayouts.get(),
            &MenuLayouts::bindSecondary);
    _data->terminals->setAdministratorLaunch([this](const QString& id, QString* error) {
        auto* session   = _data->session.get();
        auto* workspace = _data->workspace.get();
        if (!session || !workspace)
        {
            return false;
        }
        const auto ready = [&] {
            if (_data->session.get() != session || _data->workspace.get() != workspace
                || !_data->settingsWindows.isEmpty() || _data->lineflowWindow || !_data->sourceWindows.isEmpty()
                || _data->closePending || !_data->terminals->terminalIds().contains(id))
            {
                if (error)
                {
                    *error = tr("Close editors and settings and keep the selected session open before restarting.");
                }
                return false;
            }
            return _data->terminals->canRelaunch(error);
        };
        if (!ready())
        {
            return false;
        }
        if (QMessageBox::question(
                _data->window.get(),
                tr("Restart as administrator"),
                tr("Termaster will reopen this workspace. Plugins and scripts will also run as administrator until exit. "
                   "Screen history is not saved. Continue only if you trust this workspace and installed plugins."),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No)
            != QMessageBox::Yes)
        {
            if (error)
            {
                *error = tr("Administrator launch cancelled.");
            }
            return false;
        }
        if (!ready())
        {
            return false;
        }
        _data->saves.flush();
        if (!saveWorkspace(error))
        {
            return false;
        }

        // Release the exclusive workspace log before the new process opens it.
        Logger::Settings paused;
        paused.console = false;
        paused.file    = false;
        paused.gui     = false;
        if (!_data->logging.configure(paused, _data->logging.directory(), error))
        {
            return false;
        }
        if (!ApplicationElevation::relaunch({workspace->filePath().toString(), id}, error))
        {
            _configureLogging();
            return false;
        }
        exit(0);
        return true;
    });
    _data->terminals->setSaveQueue(_data->saves);
    _data->terminals->setProcessorRegistry(_data->plugins.processors());
    connect(_data->terminals.get(),
            &TerminalController::compositionEditorRequested,
            this,
            [this](const QString& id, const QString& kind) {
                if (kind == "lineflow" || kind == "tap")
                {
                    _showLineflowEditor();
                    if (_data->lineflowWindow)
                    {
                        _data->lineflowWindow->selectBlock(id);
                    }
                }
                else if (_data->plugins.processors().sourceTools(kind))
                {
                    _showSourceEditor(kind, id);
                }
                else
                {
                    _data->window->showMessage(tr("No editor is registered for composition type %1.").arg(kind));
                }
            });
    _data->plugins.setSettingsWidgets(&settingsWidgets());
    _data->terminals->setSettingsRegistry(_data->plugins.settingsRegistry());
    _data->plugins.setHost(_data->terminals.get());
    _data->help = std::make_unique<HelpController>(commands(), _data->plugins, _data->window.get(), this);
    connect(_data->terminals.get(), &TerminalController::selectionChanged, this, [this] {
        const auto dialog = _data->settingsWindows.value(SettingsContext::Terminal);
        if (dialog && dialog->property("terminalId").toString() != _data->terminals->selectedTerminal())
        {
            _closeSettings(SettingsContext::Terminal);
        }
    });
    installEventFilter(this);
    connect(_data->window.get(), &MainWindow::openWorkspaceRequested, this, &App::_chooseWorkspace);
    connect(_data->window.get(), &MainWindow::createWorkspaceRequested, this, &App::_chooseNewWorkspace);
    connect(&_data->plugins,
            &PluginManager::errorOccurred,
            _data->window.get(),
            [window = _data->window.get()](const QString& error) { window->showMessage(error); });
    connect(_data->window.get(), &MainWindow::openSessionRequested, this, &App::_chooseSession);
    connect(_data->window.get(), &MainWindow::createSessionRequested, this, &App::_chooseNewSession);
    _updateWorkspace();
}

App::~App()
{
    _data->shuttingDown = true;
    const auto dialogs  = _data->settingsWindows.values();
    for (const auto& dialog : dialogs)
    {
        delete dialog.data();
    }
    _data->saves.flush();
    _data->saves.setErrorHandler({});
    _data->help.reset();
    _closeSourceEditors();
    delete _data->lineflowWindow.data();
    QObject::disconnect(_data->terminals.get(), nullptr, this, nullptr);
    removeEventFilter(this);
    // Stop callbacks into Data before its members begin destruction.
    for (auto* sender : _data->window->findChildren<QObject*>())
    {
        QObject::disconnect(sender, nullptr, this, nullptr);
    }
    QObject::disconnect(_data->window.get(), nullptr, this, nullptr);

    qCInfo(appLifecycleLog) << "Application shutdown started";
    _data->terminals->closeAll();
    QString error;
    if (!_data->plugins.processors().shutdown(5000, &error))
    {
        qCritical().noquote() << error;
    }
    qCInfo(appLifecycleLog) << "Application shutdown completed";
    if (!_data->logging.flush(&error))
    {
        _data->window->showMessage(error);
    }
}

int App::run()
{
    QString error;
    if (!_ensureApplicationSettings(&error))
    {
        _configureLogging(true);
        _data->window->showMessage(error);
    }
    if (!_data->plugins.start(&error))
    {
        _data->window->showMessage(error);
    }
    QHash<QString, bool> defaults;
    for (const auto& plugin : _data->plugins.plugins())
    {
        if ((plugin.info.id == "SerialTerminal" || plugin.info.id == "ConsoleTerminal"
             || plugin.info.id == "SocketTerminal" || plugin.info.id == "PythonProcessor")
            && !_data->pluginSettings.contains("enabled/" + plugin.info.id))
        {
            defaults.insert(plugin.info.id, true);
        }
    }
    if (!defaults.isEmpty() && !_data->plugins.setEnabled(defaults, &error))
    {
        _data->window->showMessage(error);
    }
    const auto resume = ApplicationElevation::resume(arguments(), ApplicationElevation::level());
    const bool opened = resume.workspace.isEmpty() ? restoreLastWorkspace(&error) :
                                                     openWorkspace(Path(resume.workspace), &error);
    if (opened && !resume.terminal.isEmpty() && !_data->terminals->resumeConsole(resume.terminal, &error))
    {
        _data->window->showMessage(error);
    }
    if (!opened)
    {
        _data->window->showWorkspaceChoice(error);
        _data->window->showMessage(error);
    }
    _applyConfiguration();
    _updateRecent();
    _data->window->show();
    return exec();
}

const ApplicationPaths& App::paths() const
{
    return _data->paths;
}
Settings& App::settings()
{
    return _data->settings;
}
SettingsWidgetRegistry& App::settingsWidgets()
{
    return _data->settingsWidgets;
}

CommandRegistry& App::commands()
{
    return _data->commands;
}
QMainWindow& App::mainWindow()
{
    return *_data->window;
}
MenubarActionContainer& App::mainMenu()
{
    return _data->window->mainMenu();
}
ToolbarActionContainer& App::toolbar()
{
    return _data->window->toolbar();
}
Workspace* App::workspace() const
{
    return _data->workspace.get();
}

QStringList App::recentWorkspaces() const
{
    QStringList result;
    if (!_data->settingsLoaded)
    {
        return result;
    }
    for (const auto& value : _data->settings.value("state/recentWorkspaces").toList())
    {
        result.append(value.toString());
    }
    return result;
}

SettingsOverlay App::configuration()
{
    if (_data->session)
    {
        return _data->session->settings();
    }
    if (_data->workspace)
    {
        return _data->workspace->settings();
    }
    return _data->applicationSettings();
}

bool App::restoreLastWorkspace(QString* error)
{
    if (!_ensureApplicationSettings(error))
    {
        return false;
    }
    if (!_data->settings.contains("state/lastWorkspace"))
    {
        return true;
    }
    const QVariant value = _data->settings.value("state/lastWorkspace");
    if (value.typeId() != QMetaType::QString || value.toString().isEmpty())
    {
        if (error)
        {
            *error = tr("Last workspace must be a nonempty file path.");
        }
        return false;
    }
    try
    {
        const Path file(value.toString());
        if (!file.isAbsolute())
        {
            if (error)
            {
                *error = tr("Last workspace path must be absolute.");
            }
            return false;
        }
        const auto canonical = file.canonical();
        if (_data->workspace && canonical && _data->workspace->filePath() == *canonical)
        {
            return true;
        }
        if (!WorkspaceProcessingEdit::recover(file, error))
        {
            return false;
        }
        auto candidate = std::make_unique<Workspace>(file, _data->applicationSettings());
        if (!candidate->load(error))
        {
            return false;
        }
        if (!_prepareWorkspaceProcessors(*candidate, error))
        {
            return false;
        }
        if (_data->workspace && !saveWorkspace(error))
        {
            return false;
        }
        const bool hadSession = bool(_data->session);
        _data->terminals->setSession(nullptr);
        _closeSettings(SettingsContext::Session);
        _closeSettings(SettingsContext::Terminal);
        _data->session.reset();
        _closeSettings(SettingsContext::Workspace);
        _closeSourceEditors();
        delete _data->lineflowWindow.data();
        _data->workspace = std::move(candidate);
        _configureLogging();
        qCInfo(appWorkspaceLog) << "Workspace activated";
        _bindWorkspaceProcessors();
        _updateWorkspace();
        if (hadSession)
        {
            emit sessionChanged();
        }
        emit workspaceChanged();
        _restoreLastSession();
        return true;
    }
    catch (const std::exception& exception)
    {
        if (error)
        {
            *error = QString::fromUtf8(exception.what());
        }
        return false;
    }
}

bool App::openWorkspace(const Path& file, QString* error)
{
    qCDebug(appWorkspaceTrace) << "Opening workspace";
    if (!_ensureApplicationSettings(error))
    {
        return false;
    }
    const auto canonical = file.canonical();
    if (_data->workspace && canonical && _data->workspace->filePath() == *canonical)
    {
        return _rememberWorkspace(*canonical, error);
    }
    if (!WorkspaceProcessingEdit::recover(file, error))
    {
        return false;
    }
    auto candidate = std::make_unique<Workspace>(file, _data->applicationSettings());
    return candidate->load(error) && _activateWorkspace(std::move(candidate), error);
}

bool App::createWorkspace(const Path& file, const QString& name, QString* error)
{
    if (!_ensureApplicationSettings(error))
    {
        return false;
    }
    auto candidate = std::make_unique<Workspace>(file, _data->applicationSettings());
    return candidate->create(name.isEmpty() ? file.stem() : name, error)
        && _activateWorkspace(std::move(candidate), error);
}

bool App::saveWorkspace(QString* error)
{
    qCDebug(appWorkspaceTrace) << "Saving workspace";
    if (!_data->workspace)
    {
        if (error)
        {
            *error = tr("No workspace is open.");
        }
        return false;
    }
    QElapsedTimer timer;
    timer.start();
    if (_data->session && !_data->terminals->capturePresentation(error))
    {
        return false;
    }
    const auto captureMs = timer.restart();
    if ((_data->session && !_data->session->sync(error)) || !_data->workspace->sync(error))
    {
        return false;
    }
    qCDebug(appWorkspaceTrace) << "Workspace capture ms" << captureMs << "sync ms" << timer.elapsed();
    _updateSessionPresentation();
    return true;
}

bool App::closeWorkspace(QString* error)
{
    qCDebug(appWorkspaceTrace) << "Closing workspace";
    if (error)
    {
        error->clear();
    }
    if (!_data->workspace)
    {
        return true;
    }
    if (!saveWorkspace(error))
    {
        return false;
    }
    return _finishWorkspaceClose(error);
}

bool App::_finishWorkspaceClose(QString* error)
{
    const bool hadSession = bool(_data->session);
    _data->terminals->setSession(nullptr);
    _closeSettings(SettingsContext::Session);
    _closeSettings(SettingsContext::Terminal);
    _data->session.reset();
    _closeSettings(SettingsContext::Workspace);
    if (!_data->plugins.processors().publishDefinitions("workspace", {}, error))
    {
        return false;
    }
    _closeSourceEditors();
    delete _data->lineflowWindow.data();
    _data->processorFavorites.reset();
    qCInfo(appWorkspaceLog) << "Workspace closed";
    _data->workspace.reset();
    _configureLogging();
    _updateWorkspace();
    if (hadSession)
    {
        emit sessionChanged();
    }
    emit workspaceChanged();
    return true;
}

bool App::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Wheel)
    {
        auto* widget  = qobject_cast<QWidget*>(watched);
        auto* control = widget;
        // Editable controls may deliver the event to their line edit.
        if (control && !qobject_cast<QComboBox*>(control) && !qobject_cast<QAbstractSpinBox*>(control)
            && !qobject_cast<QSlider*>(control))
        {
            control = control->parentWidget();
        }
        auto* combo = qobject_cast<QComboBox*>(control);
        if ((combo && !combo->view()->isVisible()) || qobject_cast<QAbstractSpinBox*>(control)
            || qobject_cast<QSlider*>(control))
        {
            auto* wheel = static_cast<QWheelEvent*>(event);
            if (wheel->modifiers() == Qt::ControlModifier && wheel->angleDelta().y() != 0)
            {
                // Keep Ctrl during propagation from a child editor. Consume it at the
                // control so Qt uses normal steps instead of accelerated Ctrl steps.
                if (control == widget)
                {
                    wheel->setModifiers(Qt::NoModifier);
                }
                return false;
            }
            // Leave wheel navigation to the enclosing scroll view, including when focused.
            event->ignore();
            return true;
        }
    }

    if (watched == _data->window.get() && event->type() == QEvent::Close)
    {
        if (!_data->closeReady)
        {
            static_cast<QCloseEvent*>(event)->ignore();
            if (_data->closePending)
            {
                return true;
            }
            QString error;
            _data->saveFailure.clear();
            if (_data->lineflowWindow
                && !_data->settings.setValue("settings/ui/lineflow/docks",
                                             QString::fromLatin1(_data->lineflowWindow->dockLayout().toBase64()),
                                             &error))
            {
                _showError(error);
                return true;
            }
            if ((_data->session
                 && !(_data->terminals->capturePresentation(&error) && _data->session->syncAsync(_data->saves, &error)))
                || (_data->workspace && !_data->workspace->syncAsync(_data->saves, &error))
                || !_data->settings.syncAsync(_data->saves, &error))
            {
                _showError(error);
                return true;
            }
            _data->closePending = true;
            _data->window->setEnabled(false);
            _data->window->showMessage(tr("Saving…"));
            if (!_data->saves.enqueue([] { return QString {}; },
                                      [this](const QString&) {
                                          if (_data->shuttingDown)
                                          {
                                              return;
                                          }
                                          _data->closePending = false;
                                          _data->window->setEnabled(true);
                                          if (!_data->saveFailure.isEmpty())
                                          {
                                              _data->window->showMessage(_data->saveFailure);
                                              return;
                                          }
                                          // A state callback may have changed a newer revision during I/O.
                                          _data->closeReady = !_data->settings.isDirty()
                                                           && (!_data->session || !_data->session->isDirty())
                                                           && (!_data->workspace || !_data->workspace->isDirty());
                                          _data->window->close();
                                      },
                                      &error))
            {
                _data->closePending = false;
                _data->window->setEnabled(true);
                _showError(error);
            }
            return true;
        }

        // Finish the close event before leaving the application event loop.
        // Auxiliary windows must not keep a closed application shell alive.
        QTimer::singleShot(0, this, [this] {
            if (_data->window->isHidden())
            {
                // Detached close buttons normally return their terminal to the main
                // window. End those hosts before Qt broadcasts application closure.
                _data->terminals->closeAll();
                quit();
            }
        });
    }
    if (watched == _data->window.get() && event->type() == QEvent::WindowStateChange && _data->fullScreenAction)
    {
        const QSignalBlocker blocker(_data->fullScreenAction);
        _data->fullScreenAction->setChecked(_data->window->isFullScreen());
    }
    return QApplication::eventFilter(watched, event);
}

void App::_setupActions()
{
    auto* create = _addAction("Workspace.New",
                              tr("&New workspace…"),
                              Icons::icon("folder-plus"),
                              QKeySequence("Ctrl+Shift+N, Ctrl+Shift+W"),
                              "file",
                              "workspace");
    create->setToolTip(tr("Create a workspace"));
    connect(create, &QAction::triggered, this, &App::_chooseNewWorkspace);
    auto* open = _addAction("Workspace.Open",
                            tr("&Open workspace…"),
                            Icons::icon("folder-open"),
                            QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O),
                            "file",
                            "workspace");
    open->setToolTip(tr("Open a workspace"));
    connect(open, &QAction::triggered, this, &App::_chooseWorkspace);
    _data->saveAction = _addAction("Workspace.Save",
                                   tr("&Save workspace"),
                                   Icons::icon("save"),
                                   QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F2),
                                   "file",
                                   "workspace");
    _data->saveAction->setToolTip(tr("Save the current workspace"));
    connect(_data->saveAction, &QAction::triggered, this, [this]() {
        QString error;
        if (!_data->workspace
            || (_data->session
                && !(_data->terminals->capturePresentation(&error) && _data->session->syncAsync(_data->saves, &error)))
            || !_data->workspace->syncAsync(_data->saves, &error))
        {
            _showError(error);
        }
    });
    _data->closeAction = _addAction("Workspace.Close",
                                    tr("&Close workspace"),
                                    Icons::icon("x"),
                                    QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W),
                                    "file",
                                    "workspace");
    _data->closeAction->setToolTip(tr("Close the current workspace"));
    connect(_data->closeAction, &QAction::triggered, this, [this]() {
        if (_data->closePending || !_data->workspace)
        {
            return;
        }
        QString error;
        if (!saveWorkspace(&error))
        {
            _showError(error);
            return;
        }
        _data->closePending = true;
        _data->window->setEnabled(false);
        _data->window->showMessage(tr("Closing workspace…"));
        QElapsedTimer timer;
        timer.start();
        _data->terminals->drainIdleViews([this, target = QPointer<Workspace>(workspace()), active = session(), timer] {
            QString failure;
            if (target && target == workspace() && active == session())
            {
                _finishWorkspaceClose(&failure);
            }
            qCDebug(appWorkspaceTrace) << "Workspace teardown ms" << timer.elapsed();
            _data->closePending = false;
            _data->window->setEnabled(true);
            _data->window->showMessage(failure);
        });
    });
    for (std::size_t index = 0; index < _data->recentWorkspaces.size(); ++index)
    {
        auto* action                   = _addAction(QString("Workspace.Recent.%1").arg(index + 1),
                                                    tr("Open recent workspace %1").arg(index + 1),
                                                    {},
                                                    {},
                                                    "file/recentWorkspaces",
                                                    "entries");
        _data->recentWorkspaces[index] = action;
        connect(action, &QAction::triggered, this, [this, action] {
            QString error;
            if (!openWorkspace(Path(action->data().toString()), &error))
            {
                _showError(error);
            }
        });
        _data->recentSessions[index] = _addAction(QString("Session.Recent.%1").arg(index + 1),
                                                  tr("Open recent session %1").arg(index + 1),
                                                  {},
                                                  {},
                                                  "session/recentSessions",
                                                  "entries");
    }
    for (const auto& action : _data->recentSessions)
    {
        connect(action, &QAction::triggered, this, [this, action] {
            QString error;
            if (!openSession(action->data().toString(), &error))
            {
                _showError(error);
            }
        });
    }
    _data->createSessionAction = _addAction("Session.New",
                                            tr("New &session…"),
                                            Icons::icon("file-plus"),
                                            {},
                                            "session",
                                            "session");
    _data->createSessionAction->setToolTip(tr("Create a session"));
    connect(_data->createSessionAction, &QAction::triggered, this, &App::_chooseNewSession);
    _data->openSessionAction = _addAction("Session.Open",
                                          tr("Open session…"),
                                          Icons::icon("folder-open"),
                                          {},
                                          "session",
                                          "session");
    _data->openSessionAction->setToolTip(tr("Open a session from this workspace"));
    connect(_data->openSessionAction, &QAction::triggered, this, &App::_chooseSession);
    _data->saveSessionAction = _addAction("Session.Save",
                                          tr("Save session"),
                                          Icons::icon("save"),
                                          {},
                                          "session",
                                          "session");
    _data->saveSessionAction->setToolTip(tr("Save the current session"));
    connect(_data->saveSessionAction, &QAction::triggered, this, [this] {
        QString error;
        if (!_data->session
            || !(_data->terminals->capturePresentation(&error) && _data->session->syncAsync(_data->saves, &error)))
        {
            _showError(error);
        }
    });
    _data->closeSessionAction = _addAction("Session.Close",
                                           tr("Close session"),
                                           Icons::icon("x"),
                                           {},
                                           "session",
                                           "session");
    _data->closeSessionAction->setToolTip(tr("Save and close this session. It will not reopen automatically."));
    connect(_data->closeSessionAction, &QAction::triggered, this, [this] {
        QString error;
        if (!closeSession(&error))
        {
            _showError(error);
        }
    });
    _data->renameSessionAction = _addAction("Session.Rename",
                                            tr("Rename session…"),
                                            Icons::icon("pencil"),
                                            {},
                                            "session",
                                            "session");
    connect(_data->renameSessionAction, &QAction::triggered, this, [this] {
        if (!_data->session)
        {
            return;
        }
        bool       accepted = false;
        const auto name     = QInputDialog::getText(_data->window.get(),
                                                    tr("Rename session"),
                                                    tr("Name:"),
                                                    QLineEdit::Normal,
                                                    _data->session->name(),
                                                    &accepted);
        if (!accepted)
        {
            return;
        }
        QString error;
        if (!renameSession(name, &error))
        {
            _showError(error);
        }
    });
    _data->workspaceSettingsAction = _addAction("Workspace.Settings",
                                                tr("Workspace settings…"),
                                                Icons::icon("sliders-horizontal"),
                                                {},
                                                "file",
                                                "settings");
    connect(_data->workspaceSettingsAction, &QAction::triggered, this, [this] {
        _showSettings(SettingsContext::Workspace);
    });
    _data->sessionSettingsAction = _addAction("Session.Settings",
                                              tr("Session settings…"),
                                              Icons::icon("sliders-horizontal"),
                                              {},
                                              "session",
                                              "settings");
    connect(_data->sessionSettingsAction, &QAction::triggered, this, [this] {
        _showSettings(SettingsContext::Session);
    });
    for (const auto& path : {"/file/recentWorkspaces", "/session/recentSessions"})
    {
        connect(static_cast<MenuActionContainer*>(mainMenu().findMenu(path))->menu(),
                &QMenu::aboutToShow,
                this,
                &App::_updateRecent);
    }
    auto* quit = _addAction("Application.Exit",
                            tr("E&xit"),
                            {},
                            QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Q),
                            "file",
                            "application");
    quit->setMenuRole(QAction::QuitRole);
    quit->setToolTip(tr("Save and exit. Reopening the workspace restores the active session."));
    connect(quit, &QAction::triggered, _data->window.get(), &QWidget::close);

    _data->editing       = std::make_unique<EditActions>(*_data->window, commands(), *mainMenu().findMenu("/edit"));
    _data->toolbarAction = _addAction("View.Toolbar", tr("&Toolbar"), Icons::icon("panel-top"), {}, "view", "panels");
    _data->toolbarAction->setCheckable(true);
    _data->toolbarAction->setChecked(false);
    _data->toolbarAction->setVisible(MainWindow::MainToolbarEnabled);
    _data->toolbarAction->setEnabled(MainWindow::MainToolbarEnabled);
    connect(_data->toolbarAction, &QAction::toggled, this, [this](bool visible) {
        if (!MainWindow::MainToolbarEnabled)
        {
            return;
        }
        toolbar().toolbar()->setVisible(visible);
        _storeViewSetting("ui/toolbarVisible", visible);
    });
    connect(toolbar().toolbar(), &QToolBar::visibilityChanged, this, [this](bool) {
        if (!_data->toolbarAction)
        {
            return;
        }
        const bool           visible = !toolbar().toolbar()->isHidden();
        const bool           changed = _data->toolbarAction->isChecked() != visible;
        const QSignalBlocker blocker(_data->toolbarAction);
        _data->toolbarAction->setChecked(visible);
        if (changed)
        {
            _storeViewSetting("ui/toolbarVisible", visible);
        }
    });
    _data->fullScreenAction = _addAction("View.FullScreen",
                                         tr("&Full screen"),
                                         {},
                                         QKeySequence(Qt::Key_F11),
                                         "view",
                                         "window");
    _data->fullScreenAction->setCheckable(true);
    connect(_data->fullScreenAction, &QAction::toggled, this, [this](bool full) {
        if (full)
        {
            _data->window->showFullScreen();
        }
        else
        {
            _data->window->showNormal();
        }
    });
    auto* preferences = _addAction("Application.Settings",
                                   tr("&Settings…"),
                                   Icons::icon("sliders-horizontal"),
                                   QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Comma),
                                   "tools",
                                   "management");
    preferences->setMenuRole(QAction::PreferencesRole);
    connect(preferences, &QAction::triggered, this, [this] { _showSettings(); });
    auto* plugins = _addAction("Application.Plugins",
                               tr("&Plugins…"),
                               Icons::icon("puzzle"),
                               {},
                               "tools",
                               "management");
    plugins->setToolTip(tr("Manage plugins"));
    connect(plugins, &QAction::triggered, this, &App::_showPluginManager);
    _data->lineflowAction = _addAction("Workspace.Processing",
                                       tr("Lineflow editor…"),
                                       Icons::icon("Lineflow"),
                                       {},
                                       "tools",
                                       "management");
    _data->lineflowAction->setToolTip(tr("Edit reusable workspace processor blocks"));
    connect(_data->lineflowAction, &QAction::triggered, this, &App::_showLineflowEditor);
    connect(&_data->plugins.processors(), &ProcessorRegistry::changed, this, &App::_updateSourceActions);
    _updateSourceActions();

    auto* contents = _addAction("Help.Contents",
                                tr("Help contents"),
                                QApplication::style()->standardIcon(QStyle::SP_DialogHelpButton),
                                QKeySequence(Qt::Key_F1),
                                "help",
                                "documentation");
    connect(contents, &QAction::triggered, this, [this] { _data->help->showContext(QApplication::focusWidget()); });
    auto* about = _addAction("Help.About", tr("&About Termaster"), windowIcon(), {}, "help", "about");
    about->setMenuRole(QAction::AboutRole);
    connect(about, &QAction::triggered, this, [this]() {
        QMessageBox::about(_data->window.get(), tr("About Termaster"), tr("Termaster %1").arg(Version::shortVersion));
    });
    auto* thirdParty = _addAction("Help.ThirdParty",
                                  tr("Third-party &components…"),
                                  Icons::icon("blocks"),
                                  {},
                                  "help",
                                  "about");
    connect(thirdParty, &QAction::triggered, this, [this] {
        if (!_data->thirdPartyWindow)
        {
            _data->thirdPartyWindow = new ThirdPartyDialog(_data->window.get());
        }
        _data->thirdPartyWindow->show();
        _data->thirdPartyWindow->raise();
        _data->thirdPartyWindow->activateWindow();
    });
}

void App::_showPluginManager()
{
    if (!_data->pluginWindow)
    {
        _data->pluginWindow = createPluginManagerWindow(_data->plugins, _data->window.get());
        _data->pluginWindow->setAttribute(Qt::WA_DeleteOnClose);
    }
    _data->pluginWindow->show();
    _data->pluginWindow->raise();
    _data->pluginWindow->activateWindow();
}

void App::_updateSourceActions()
{
    auto&      registry = _data->plugins.processors();
    const auto kinds    = registry.sourceKinds();
    const auto existing = _data->sourceActions.keys();
    for (const auto& kind : existing)
    {
        if (!kinds.contains(kind))
        {
            const auto action = _data->sourceActions.take(kind);
            if (action)
            {
                commands().remove(action->property("sourceActionId").toString());
            }
        }
    }
    for (const auto& kind : kinds)
    {
        if (_data->sourceActions.contains(kind))
        {
            continue;
        }
        const auto tools = registry.sourceTools(kind);
        if (!tools || tools->newActionId.isEmpty())
        {
            continue;
        }
        auto* action = _addAction(tools->newActionId,
                                  tools->newActionTitle,
                                  Icons::icon(tools->iconName),
                                  {},
                                  "tools",
                                  "management");
        action->setProperty("sourceActionId", tools->newActionId);
        action->setEnabled(bool(_data->workspace));
        connect(action, &QAction::triggered, this, [this, kind] { _showSourceEditor(kind); });
        _data->sourceActions.insert(kind, action);
    }
}

void App::_closeSourceEditors()
{
    const auto editors = _data->sourceWindows;
    _data->sourceWindows.clear();
    for (const auto& editor : editors)
    {
        delete editor.data();
    }
}

void App::_showSourceEditor(const QString& kind, const QString& id)
{
    const auto tools = _data->plugins.processors().sourceTools(kind);
    if (!tools || !_data->workspace)
    {
        return;
    }
    const auto windowKey = kind + '\n' + id;
    if (const auto existing = _data->sourceWindows.value(windowKey))
    {
        existing->show();
        existing->raise();
        existing->activateWindow();
        return;
    }
    auto definition = _data->workspace->processorDefinitions().value(id).toMap();
    if (!id.isEmpty() && definition.value("kind").toString() != kind)
    {
        _data->window->showMessage(tr("Source definition is unavailable: %1").arg(id));
        return;
    }
    if (id.isEmpty())
    {
        QSet<QString> names;
        for (const auto& value : _data->workspace->processorDefinitions().values())
        {
            names.insert(value.toMap().value("name").toString());
        }
        definition.insert("name", numberedName(tools->title, names));
    }
    const QPointer<Workspace> workspace(_data->workspace.get());
    auto                      key    = std::make_shared<QString>(windowKey);
    auto*                     editor = new SourceEditorDialog(
        definition,
        tools,
        _data->plugins.processors(),
        _data->settingsWidgets,
        [this, workspace, key, kind](const QVariantMap& baseline, const QVariantMap& requested, QString* error) {
            if (!workspace || _data->workspace.get() != workspace)
            {
                if (error)
                {
                    *error = tr("The script workspace is no longer open.");
                }
                return false;
            }
            const auto current = workspace->processorDefinitions().values();
            const auto id      = requested.value("id").toString();
            if ((!baseline.value("id").toString().isEmpty() && current.value(id).toMap() != baseline)
                || (baseline.value("id").toString().isEmpty() && current.contains(id)))
            {
                if (error)
                {
                    *error = tr("The source definition changed in another editor.");
                }
                return false;
            }
            const auto candidate = requested;
            auto       draft     = current;
            draft.insert(id, candidate);
            if (!WorkspaceProcessingEdit::apply(*workspace,
                                                _data->session.get(),
                                                _data->plugins.processors(),
                                                current,
                                                draft,
                                                {},
                                                error))
            {
                return false;
            }
            if (const auto window = _data->sourceWindows.take(*key))
            {
                _data->sourceWindows.insert(kind + '\n' + id, window);
            }
            *key = kind + '\n' + id;
            return true;
        },
        _data->window.get());
    editor->setDefaultDirectory(_data->workspace->filePath().toString() + ".d/scripts");
    editor->setWorkspaceDirectory(_data->workspace->filePath().parent().toString());
    editor->setDefinitions(_data->workspace->processorDefinitions().values());
    editor->setAttribute(Qt::WA_DeleteOnClose);
    _data->sourceWindows.insert(windowKey, editor);
    connect(editor, &SourceEditorDialog::restartRequested, this, [this](const QString& target) {
        QString error;
        if (!_data->terminals->controlProcessing(target, true, &error))
        {
            _data->window->showMessage(error);
        }
    });
    connect(editor, &SourceEditorDialog::stopRequested, this, [this](const QString& target) {
        QString error;
        if (!_data->terminals->controlProcessing(target, false, &error))
        {
            _data->window->showMessage(error);
        }
    });
    editor->show();
}

void App::_showLineflowEditor()
{
    if (!_data->workspace)
    {
        return;
    }
    if (!_data->lineflowWindow)
    {
        QPointer<Workspace> workspace(_data->workspace.get());
        _data->lineflowWindow = new LineflowEditorDialog(
            workspace->processorDefinitions().values(),
            _data->plugins.processors(),
            _data->settingsWidgets,
            [this, workspace](const QVariantMap&                         baseline,
                              const QVariantMap&                         draft,
                              const QList<ProcessorRefactoring::Rename>& renames,
                              QString*                                   error) -> LineflowEditorDialog::ApplyResult {
                if (!workspace || _data->workspace.get() != workspace.data())
                {
                    if (error)
                    {
                        *error = tr("The editor workspace is no longer open.");
                    }
                    return false;
                }
                if (!WorkspaceProcessingEdit::apply(*workspace,
                                                    _data->session.get(),
                                                    _data->plugins.processors(),
                                                    baseline,
                                                    draft,
                                                    renames,
                                                    error))
                {
                    return false;
                }
                return LineflowEditorDialog::ApplyResult(true, workspace->processorDefinitions().values());
            },
            _data->window.get(),
            _data->processorFavorites.get());
        _data->lineflowWindow->restoreDockLayout(
            QByteArray::fromBase64(_data->settings.value("settings/ui/lineflow/docks").toString().toLatin1()));
        connect(_data->lineflowWindow, &LineflowEditorDialog::dockLayoutChanged, this, [this](const QByteArray& state) {
            QString error;
            if (!_data->settings.setValue("settings/ui/lineflow/docks", QString::fromLatin1(state.toBase64()), &error))
            {
                _data->window->showMessage(error);
            }
        });
        connect(_data->lineflowWindow,
                &LineflowEditorDialog::compositionEditorRequested,
                this,
                [this](const QString& id, const QString& kind) {
                    if (_data->plugins.processors().sourceTools(kind))
                    {
                        _showSourceEditor(kind, id);
                    }
                    else
                    {
                        _data->window->showMessage(
                            tr("No editor is registered for composition %1 (%2).").arg(id, kind));
                    }
                });
        _data->lineflowWindow->setWorkspaceDirectory(workspace->filePath().parent().toString());
        _data->lineflowWindow->setAttribute(Qt::WA_DeleteOnClose);
    }
    _data->lineflowWindow->show();
    _data->lineflowWindow->raise();
    _data->lineflowWindow->activateWindow();
}

bool App::_ensureApplicationSettings(QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (_data->settingsLoaded)
    {
        return true;
    }
    if (!_data->settings.load(error))
    {
        return false;
    }
    for (const auto& key : {"settings", "state"})
    {
        if (_data->settings.contains(key) && _data->settings.value(key).typeId() != QMetaType::QVariantMap)
        {
            if (error)
            {
                *error = tr("Application field '%1' must be a mapping.").arg(key);
            }
            return false;
        }
    }
    if (_data->settings.contains("state/recentWorkspaces"))
    {
        const auto recent = _data->settings.value("state/recentWorkspaces");
        if (recent.typeId() != QMetaType::QVariantList || recent.toList().size() > 10)
        {
            if (error)
            {
                *error = tr("Recent workspaces must be a list of at most 10 file paths.");
            }
            return false;
        }
        QSet<QString> seen;
        for (const auto& value : recent.toList())
        {
            const QString path = value.toString();
            if (value.typeId() != QMetaType::QString || path.isEmpty() || path.contains(QChar::Null)
                || !Path(path).isAbsolute() || seen.contains(path))
            {
                if (error)
                {
                    *error = tr("Recent workspace entries must be unique absolute file paths.");
                }
                return false;
            }
            seen.insert(path);
        }
    }
    const auto assignments = _data->settings.value("settings/shortcuts", QVariantMap {});
    if (assignments.typeId() != QMetaType::QVariantMap)
    {
        if (error)
        {
            *error = tr("Application shortcuts must be a mapping.");
        }
        return false;
    }
    if (!_data->shortcuts.setAssignments(assignments.toMap(), error))
    {
        return false;
    }
    _data->settingsLoaded = true;
    _configureLogging();
    qCInfo(appLifecycleLog) << "Application settings loaded";
    return true;
}

bool App::_rememberWorkspace(const Path& file, QString* error)
{
    const bool existed   = _data->settings.contains("state/lastWorkspace");
    const auto old       = _data->settings.value("state/lastWorkspace");
    const bool hadRecent = _data->settings.contains("state/recentWorkspaces");
    const auto oldRecent = _data->settings.value("state/recentWorkspaces");
    auto       recent    = recentWorkspaces();
    recent.removeAll(file.toString());
    recent.prepend(file.toString());
    while (recent.size() > 10)
    {
        recent.removeLast();
    }
    QVariantList entries;
    for (const auto& path : recent)
    {
        entries.append(path);
    }
    const auto rollback = [&] {
        if (existed)
        {
            _data->settings.setValue("state/lastWorkspace", old);
        }
        else
        {
            _data->settings.remove("state/lastWorkspace");
        }
        if (hadRecent)
        {
            _data->settings.setValue("state/recentWorkspaces", oldRecent);
        }
        else
        {
            _data->settings.remove("state/recentWorkspaces");
        }
    };
    if (!_data->settings.setValue("state/lastWorkspace", file.toString(), error))
    {
        return false;
    }
    if (!_data->settings.setValue("state/recentWorkspaces", entries, error) || !_data->settings.sync(error))
    {
        rollback();
        return false;
    }
    _updateRecent();
    return true;
}

bool App::_activateWorkspace(std::unique_ptr<Workspace> candidate, QString* error)
{
    if (!_prepareWorkspaceProcessors(*candidate, error))
    {
        return false;
    }

    if (_data->workspace && !saveWorkspace(error))
    {
        return false;
    }
    if (!_rememberWorkspace(candidate->filePath(), error))
    {
        return false;
    }
    const bool hadSession = bool(_data->session);
    _data->terminals->setSession(nullptr);
    _closeSettings(SettingsContext::Session);
    _closeSettings(SettingsContext::Terminal);
    _data->session.reset();
    _closeSettings(SettingsContext::Workspace);
    _closeSourceEditors();
    delete _data->lineflowWindow.data();
    _data->workspace = std::move(candidate);
    _configureLogging();
    qCInfo(appWorkspaceLog) << "Workspace activated";
    _bindWorkspaceProcessors();
    _updateWorkspace();
    if (hadSession)
    {
        emit sessionChanged();
    }
    emit workspaceChanged();
    _restoreLastSession();
    return true;
}

bool App::_prepareWorkspaceProcessors(Workspace& workspace, QString* error)
{
    const auto validate = [this](const QVariantMap& values, QString* error) {
        const auto definitions = ProcessorRegistry::parseDefinitions(values, error);
        return definitions && _data->plugins.processors().validatePublication("workspace", *definitions, error);
    };
    if (!validate(workspace.processorDefinitions().values(), error))
    {
        return false;
    }
    workspace.setProcessorValidator(validate);
    return true;
}

void App::_bindWorkspaceProcessors()
{
    const QPointer<Workspace> workspace(_data->workspace.get());
    _data->processorFavorites = std::make_unique<
        ProcessorFavorites>(workspace->state().node("processing"), [this, workspace](QString* error) {
        if (!workspace || _data->workspace.get() != workspace)
        {
            if (error)
            {
                *error = tr("The favorites workspace is no longer open.");
            }
            return false;
        }
        return workspace->syncAsync(_data->saves, error);
    });
    _data->terminals->setProcessorFavorites(*_data->processorFavorites);

    const auto publish = [this] {
        QString    error;
        const auto definitions = ProcessorRegistry::parseDefinitions(_data->workspace->processorDefinitions().values(),
                                                                     &error);
        if (!definitions || !_data->plugins.processors().publishDefinitions("workspace", *definitions, &error))
        {
            _data->window->showMessage(tr("Cannot publish workspace processors: %1").arg(error));
        }
    };
    connect(_data->workspace.get(), &Workspace::processorsChanged, this, publish);
    publish();
}

void App::_updateWorkspace()
{
    const bool open = bool(_data->workspace);
    for (const auto& action : _data->sourceActions)
    {
        if (action)
        {
            action->setEnabled(open);
        }
    }
    if (_data->lineflowAction)
    {
        _data->lineflowAction->setEnabled(open);
    }
    if (_data->workspaceSettingsAction)
    {
        _data->workspaceSettingsAction->setEnabled(open);
    }
    if (_data->saveAction)
    {
        _data->saveAction->setEnabled(open);
    }
    if (_data->closeAction)
    {
        _data->closeAction->setEnabled(open);
    }
    if (open)
    {
        _data->window->setWorkspace(_data->workspace->name(), _data->workspace->filePath().toString());
    }
    else
    {
        _data->window->showWorkspaceChoice();
    }
    _updateSession();
}

void App::_configureLogging(bool allowUnloadedSettings)
{
    if (!_data->settingsLoaded && !allowUnloadedSettings)
    {
        return;
    }

    QString error;
    try
    {
        const auto& schema  = *_data->schema("Logging.yaml");
        // Unrelated invalid preferences must not erase a saved logging opt-out.
        const auto snapshot = _data->settings.value("settings/logging", QVariantMap {});
        if (snapshot.typeId() != QMetaType::QVariantMap)
        {
            throw std::runtime_error("Logging settings must be a mapping.");
        }
        const auto values = schema.withDefaults(snapshot.toMap());
        const auto errors = schema.validate(values);
        if (!errors.isEmpty())
        {
            error = tr("Invalid logging setting %1: %2").arg(errors.first().path, errors.first().message);
        }
        else
        {
            const QStringList levels {"trace", "debug", "info", "warning", "error", "critical"};
            Logger::Settings  policy;
            policy.minimumLevel = static_cast<Logger::Level>(levels.indexOf(values.value("minimumLevel").toString()));
            policy.console      = values.value("console").toBool();
            policy.file         = values.value("file").toBool();
            policy.gui          = false;
            policy.maximumFileBytes = values.value("maximumFileBytes").toULongLong();
            policy.retainedFiles    = values.value("retainedFiles").toULongLong();
            const auto tags         = values.value("tagLevels").toMap();
            for (auto it = tags.cbegin(); it != tags.cend(); ++it)
            {
                policy.tagLevels.emplace(it.key().toStdString(),
                                         static_cast<Logger::Level>(levels.indexOf(it.value().toString())));
            }
            const auto directory = _data->workspace ? _data->workspace->filePath().parent().join("logs") :
                                                      _data->paths.logsDirectory();
            _data->logging.configure(policy, directory, &error);
        }
    }
    catch (const std::exception& exception)
    {
        error = QString::fromUtf8(exception.what());
    }
    if (!error.isEmpty())
    {
        _data->window->showMessage(tr("Logging: %1").arg(error));
        qCWarning(appLifecycleLog).noquote() << "Logging configuration failed:" << error;
    }
}

void App::_applyAppearance()
{
    auto*      draft = _data->appearancePreview ? _data->appearancePreview->pageModel("interface.appearance") : nullptr;
    const auto appearance = _data->workspace ? _data->workspace->settings() : _data->applicationSettings();
    const auto requested  = draft ? draft->value("style").toString() :
                                    appearance.value("ui/style", "default").toString();
    const auto styleName  = requested == "default" ? _data->defaultStyle : requested;
    if (style()->name().compare(styleName, Qt::CaseInsensitive) != 0 && !QApplication::setStyle(styleName))
    {
        qCWarning(appSettingsTrace) << "Unavailable widget style" << styleName;
        if (style()->name() != _data->defaultStyle)
        {
            QApplication::setStyle(_data->defaultStyle);
        }
    }
    const auto  theme  = draft ? draft->value("theme").toString() : appearance.value("ui/theme", "system").toString();
    const auto& themes = InterfaceTheme::catalog();
    const auto  preset = themes.constFind(theme);
    if (preset != themes.cend())
    {
        QGuiApplication::styleHints()->setColorScheme(preset->scheme);
        QApplication::setPalette(preset->palette);
        _data->customPalette = true;
        return;
    }

    if (_data->customPalette)
    {
        QPalette platform;
        platform.setResolveMask(0);
        QApplication::setPalette(platform);
        _data->customPalette = false;
    }
    QGuiApplication::styleHints()->setColorScheme(theme == "light" ? Qt::ColorScheme::Light :
                                                  theme == "dark"  ? Qt::ColorScheme::Dark :
                                                                     Qt::ColorScheme::Unknown);
}

void App::_applyConfiguration()
{
    qCDebug(appSettingsTrace) << "Applying application configuration";
    _applyAppearance();
    _configureLogging();
    const QScopedValueRollback guard(_data->applyingConfiguration, true);
    for (const auto& target : ActionLayoutPage::targets())
    {
        const auto value = _data->applicationSettings().value(ActionLayoutPage::path(target));
        const auto cause = _data->layouts.validate(target, value);
        if (!cause.isEmpty())
        {
            qCWarning(appLifecycleLog) << "Using default layout for" << target << cause;
        }
        _data->committedLayouts.insert(target, value);
    }
    if (_data->menuLayouts)
    {
        _data->menuLayouts->refresh();
    }
    if (_data->terminals)
    {
        _data->terminals->refreshMainToolbar();
    }
    const bool toolbarVisible = MainWindow::MainToolbarEnabled
                             && _data->applicationSettings().value("ui/toolbarVisible", false).toBool();
    if (_data->toolbarAction)
    {
        _data->toolbarAction->setChecked(toolbarVisible);
    }
    toolbar().toolbar()->setVisible(toolbarVisible);
}

void App::_updateRecent()
{
    const auto workspaces = recentWorkspaces();
    const auto sessions   = _data->workspace ? _data->workspace->recentSessions() : QStringList {};
    for (std::size_t index = 0; index < _data->recentWorkspaces.size(); ++index)
    {
        auto*      action  = _data->recentWorkspaces[index].data();
        const bool present = index < static_cast<std::size_t>(workspaces.size());
        action->setVisible(present);
        if (present)
        {
            const auto path = workspaces.at(index);
            action->setText(QString("&%1 %2").arg((index + 1) % 10).arg(Path(path).name().replace('&', "&&")));
            action->setToolTip(path);
            action->setData(path);
        }
        auto*      session    = _data->recentSessions[index].data();
        const bool hasSession = index < static_cast<std::size_t>(sessions.size());
        session->setVisible(hasSession);
        session->setEnabled(hasSession);
        if (hasSession)
        {
            session->setData(sessions.at(index));
        }
        session->setToolTip(tr("Open this session configuration"));
        if (hasSession)
        {
            const auto id        = sessions.at(index);
            QString    label     = id;
            const auto directory = _data->workspace->sessionDirectory(id);
            if (_data->session && _data->session->id() == id)
            {
                label = _data->session->name();
            }
            else if (directory)
            {
                Session saved(*directory, _data->workspace->settings());
                if (saved.load() && saved.id() == id)
                {
                    label = saved.name();
                }
            }
            session->setText(QString("&%1 %2").arg((index + 1) % 10).arg(label.replace('&', "&&")));
            session->setToolTip(directory ? directory->join("session.yaml").toString() : id);
        }
    }
    static_cast<MenuActionContainer*>(mainMenu().findMenu("/file/recentWorkspaces"))
        ->menu()
        ->setEnabled(!workspaces.isEmpty());
    static_cast<MenuActionContainer*>(mainMenu().findMenu("/session/recentSessions"))
        ->menu()
        ->setEnabled(!sessions.isEmpty());
}

void App::_chooseWorkspace()
{
    const QString file = QFileDialog::
        getOpenFileName(_data->window.get(),
                        tr("Open workspace"),
                        _data->workspace ? _data->workspace->filePath().parent().toString() : Path::home().toString(),
                        tr("Termaster workspaces (*.termaster);;YAML files (*.yaml *.yml);;All files (*)"));
    if (file.isEmpty())
    {
        return;
    }
    QString error;
    if (!openWorkspace(Path(file), &error))
    {
        _showError(error);
    }
}

void App::_chooseNewWorkspace()
{
    QFileDialog dialog(_data->window.get(), tr("Create workspace"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setNameFilter(tr("Termaster workspaces (*.termaster)"));
    dialog.setDefaultSuffix("termaster");
    dialog.setOption(QFileDialog::DontConfirmOverwrite);
    dialog.setDirectory(_data->workspace ? _data->workspace->filePath().parent().toString() : Path::home().toString());
    QSet<QString> occupied;
    for (const auto& file :
         dialog.directory().entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
    {
        if (file.suffix().compare("termaster", Qt::CaseInsensitive) == 0)
        {
            const auto stem = file.completeBaseName();
            occupied.insert(stem.startsWith("Workspace ", Qt::CaseInsensitive) ? "Workspace " + stem.mid(10) : stem);
        }
    }
    dialog.selectFile(numberedName("Workspace", occupied) + ".termaster");
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    const QString file = dialog.selectedFiles().value(0);
    if (file.isEmpty())
    {
        return;
    }
    const Path path(file);
    QString    error;
    if (!createWorkspace(path, path.stem(), &error))
    {
        _showError(error);
    }
}

void App::_showError(const QString& error)
{
    _data->window->showMessage(error);
    QMessageBox::warning(_data->window.get(), tr("Termaster"), error);
}

void App::_storeViewSetting(const QString& key, bool value)
{
    if (_data->applyingConfiguration || !_data->settingsLoaded)
    {
        return;
    }
    QString error;
    if (!_data->applicationSettings().setValue(key, value, &error))
    {
        _data->window->showMessage(error);
    }
}

QAction* App::_addAction(const QString&      id,
                         const QString&      text,
                         const QIcon&        icon,
                         const QKeySequence& shortcut,
                         const QString&      menu,
                         const QString&      group)
{
    auto* command = commands().create(id, text, icon, shortcut);
    auto* action  = command->newAction(_data->window.get());
    _data->window->addAction(action);
    mainMenu().findMenu('/' + menu)->addAction(action, group);
    return action;
}

Session* App::session() const
{
    return _data->session.get();
}

bool App::createSession(const QString& requestedName, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (!_data->workspace)
    {
        if (error)
        {
            *error = tr("No workspace is open.");
        }
        return false;
    }
    if (_data->session && !(_data->terminals->capturePresentation(error) && _data->session->sync(error)))
    {
        return false;
    }
    const auto root = _data->workspace->sessionsDirectory();
    if (!root.createDirectories(error))
    {
        return false;
    }
    const auto generated = requestedName.isEmpty() ? nextSessionName(*_data->workspace, _data->labels, error) :
                                                     std::optional<QString>(requestedName);
    if (!generated)
    {
        return false;
    }
    const auto id        = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto directory = root.join(id);
    const auto name      = *generated;
    auto       candidate = std::make_unique<Session>(directory, _data->workspace->settings());
    if (!candidate->create(id, name, error))
    {
        return false;
    }
    if (!_data->workspace->registerSession(id, directory, error))
    {
        QFile::remove(candidate->filePath().toString());
        QDir().rmdir(directory.toString());
        return false;
    }
    if (_activateSession(std::move(candidate), error))
    {
        return true;
    }
    _data->workspace->unregisterSession(id);
    QFile::remove(directory.join("session.yaml").toString());
    QDir().rmdir(directory.toString());
    return false;
}

bool App::openSession(const QString& id, QString* error)
{
    qCDebug(appSessionTrace) << "Opening session";
    if (error)
    {
        error->clear();
    }
    if (!_data->workspace)
    {
        if (error)
        {
            *error = tr("No workspace is open.");
        }
        return false;
    }
    const auto directory = _data->workspace->sessionDirectory(id, error);
    if (!directory)
    {
        return false;
    }
    if (_data->session && _data->session->id() == id)
    {
        return true;
    }
    auto candidate = std::make_unique<Session>(*directory, _data->workspace->settings());
    if (!candidate->load(error))
    {
        return false;
    }
    if (candidate->id() != id)
    {
        if (error)
        {
            *error = tr("Session ID does not match its workspace catalog entry.");
        }
        return false;
    }
    return _activateSession(std::move(candidate), error);
}

bool App::saveSession(QString* error)
{
    qCDebug(appSessionTrace) << "Saving session";
    if (error)
    {
        error->clear();
    }
    if (!_data->session)
    {
        if (error)
        {
            *error = tr("No session is open.");
        }
        return false;
    }
    if (!(_data->terminals->capturePresentation(error) && _data->session->sync(error)))
    {
        return false;
    }
    _updateSessionPresentation();
    return true;
}

bool App::renameSession(const QString& name, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (!_data->session)
    {
        if (error)
        {
            *error = tr("No session is open.");
        }
        return false;
    }
    const auto previous = _data->session->name();
    if (!_data->session->setName(name, error))
    {
        return false;
    }
    if (!saveSession(error))
    {
        _data->session->setName(previous);
        return false;
    }
    emit sessionChanged();
    return true;
}

bool App::closeSession(QString* error)
{
    qCDebug(appSessionTrace) << "Closing session";
    if (error)
    {
        error->clear();
    }
    if (_data->session && !(_data->terminals->capturePresentation(error) && _data->session->sync(error)))
    {
        return false;
    }
    if (_data->workspace)
    {
        auto       state    = _data->workspace->state();
        const bool hadLast  = state.contains("lastSession");
        const auto previous = state.value("lastSession");
        if (hadLast && (!state.remove("lastSession", error) || !_data->workspace->sync(error)))
        {
            state.setValue("lastSession", previous);
            return false;
        }
    }
    if (!_data->session)
    {
        return true;
    }
    _data->terminals->setSession(nullptr);
    _closeSettings(SettingsContext::Session);
    _closeSettings(SettingsContext::Terminal);
    _data->session.reset();
    qCInfo(appSessionLog) << "Session closed";
    _updateSession();
    emit sessionChanged();
    return true;
}

void App::_restoreLastSession()
{
    if (!_data->workspace || _data->session)
    {
        return;
    }
    const auto state = _data->workspace->state();
    if (!state.contains("lastSession"))
    {
        return;
    }
    const auto value = state.value("lastSession");
    QString    error;
    if (value.typeId() != QMetaType::QString || value.toString().isEmpty() || value.toString().size() > 128
        || value.toString().contains(QChar::Null))
    {
        error = tr("Last session must be a nonempty catalog ID of at most 128 characters.");
    }
    else if (openSession(value.toString(), &error))
    {
        return;
    }
    _data->window->showMessage(tr("Cannot restore last session: %1").arg(error));
}

bool App::_activateSession(std::unique_ptr<Session> candidate, QString* error)
{
    if (_data->session && !(_data->terminals->capturePresentation(error) && _data->session->sync(error)))
    {
        return false;
    }
    auto       state        = _data->workspace->state();
    const bool hadRecent    = state.contains("recentSessions");
    const auto previous     = state.value("recentSessions");
    const bool hadLast      = state.contains("lastSession");
    const auto previousLast = state.value("lastSession");
    if (!_data->workspace->rememberSession(candidate->id(), error))
    {
        return false;
    }
    if (((!hadLast || previousLast.toString() != candidate->id())
         && !state.setValue("lastSession", candidate->id(), error))
        || !_data->workspace->sync(error))
    {
        if (hadLast)
        {
            state.setValue("lastSession", previousLast);
        }
        else
        {
            state.remove("lastSession");
        }
        if (hadRecent)
        {
            state.setValue("recentSessions", previous);
        }
        else
        {
            state.remove("recentSessions");
        }
        return false;
    }
    _data->terminals->setSession(nullptr);
    _closeSettings(SettingsContext::Session);
    _data->session = std::move(candidate);
    qCInfo(appSessionLog) << "Session activated" << _data->session->id();
    _data->terminals->setSession(_data->session.get());
    _updateSession();
    emit sessionChanged();
    return true;
}

void App::_updateSessionPresentation()
{
    const bool workspace = bool(_data->workspace);
    const bool session   = bool(_data->session);
    _data->createSessionAction->setEnabled(workspace);
    _data->openSessionAction->setEnabled(workspace);
    for (auto* action : {_data->saveSessionAction.data(),
                         _data->closeSessionAction.data(),
                         _data->renameSessionAction.data(),
                         _data->sessionSettingsAction.data()})
    {
        action->setEnabled(session);
    }
    _data->window->setSession(session ? _data->session->name() : QString {},
                              session ? _data->session->filePath().toString() : QString {},
                              session ? _data->session->objects().values().size() : 0,
                              session ? _data->session->links().values().size() : 0);
    if (_data->session)
    {
        const auto id    = _data->session->id();
        const auto label = _data->session->name().replace('&', "&&");
        for (std::size_t index = 0; index < _data->recentSessions.size(); ++index)
        {
            auto* action = _data->recentSessions[index].data();
            if (action && action->data().toString() == id)
            {
                action->setText(QString("&%1 %2").arg((index + 1) % 10).arg(label));
            }
        }
    }
}

void App::_updateSession()
{
    _updateSessionPresentation();
    _applyConfiguration();
    _data->terminals->applySettings();
    _updateRecent();
}

void App::_chooseNewSession()
{
    if (!_data->workspace)
    {
        return;
    }
    QString    error;
    const auto defaultName = nextSessionName(*_data->workspace, _data->labels, &error);
    if (!defaultName)
    {
        _showError(error);
        return;
    }
    bool       accepted = false;
    const auto name     = QInputDialog::getText(_data->window.get(),
                                                tr("Create session"),
                                                tr("Name:"),
                                                QLineEdit::Normal,
                                                *defaultName,
                                                &accepted);
    if (!accepted)
    {
        return;
    }
    if (!createSession(name, &error))
    {
        _showError(error);
    }
}

void App::_chooseSession()
{
    if (!_data->workspace)
    {
        return;
    }
    const auto catalog = _data->workspace->sessionDirectories();
    if (catalog.isEmpty())
    {
        _data->window->showMessage(tr("This workspace has no saved sessions."));
        return;
    }
    const QDir                  root(_data->workspace->sessionsDirectory().toString());
    QList<SessionPicker::Entry> entries;
    for (auto entry = catalog.cbegin(); entry != catalog.cend(); ++entry)
    {
        const auto name      = sessionLabel(*_data->workspace, _data->labels, entry.key(), entry.value(), nullptr);
        const auto directory = entry.value().toString();
        entries.append({name.value_or(tr("Unavailable session")),
                        entry.key(),
                        directory.isEmpty() ? QString {} : root.relativeFilePath(directory)});
    }
    SessionPicker picker(entries, _data->window.get());
    if (picker.exec() != QDialog::Accepted)
    {
        return;
    }

    QString error;
    if (!openSession(picker.selectedSession(), &error))
    {
        _showError(error);
    }
}

void App::_showSettings(SettingsContext context)
{
    if ((context == SettingsContext::Workspace && !_data->workspace)
        || (context == SettingsContext::Session && !_data->session)
        || (context == SettingsContext::Terminal && _data->terminals->selectedTerminal().isEmpty()))
    {
        return;
    }
    _data->settingsWindow = _data->settingsWindows.value(context);
    if (!_data->settingsWindow)
    {
        auto* workspace      = _data->workspace.get();
        auto* session        = _data->session.get();
        auto  favorites      = context == SettingsContext::Workspace ?
                                   std::make_shared<ProcessorFavoritesDraft>(*_data->processorFavorites) :
                                   nullptr;
        auto  interfaceDraft = context == SettingsContext::Application ?
                                   std::make_shared<InterfaceDraft>(_data->settings, _data->layouts) :
                                   nullptr;
        auto* dialog         = new SettingsDialog(
            settingsWidgets(),
            [this, context, favorites, interfaceDraft](QString* error) {
                if (context == SettingsContext::Application)
                {
                    const auto assignments = _data->settings.value("settings/shortcuts", QVariantMap {}).toMap();
                    const auto validation  = _data->shortcuts.validateAssignments(assignments);
                    if (!validation.isEmpty())
                    {
                        if (error)
                        {
                            *error = validation;
                        }
                        return false;
                    }
                    if (!interfaceDraft->persist(_data->saves, error))
                    {
                        return false;
                    }
                    return _data->shortcuts.setAssignments(assignments, error);
                }
                if (context == SettingsContext::Workspace)
                {
                    return _data->workspace && _data->processorFavorites
                        && favorites->apply(*_data->processorFavorites, error)
                        && _data->workspace->syncAsync(_data->saves, error);
                }
                if (context == SettingsContext::Terminal)
                {
                    auto* dialog = _data->settingsWindows.value(context).data();
                    return dialog && _data->terminals->saveSettings(*dialog, error);
                }
                return _data->session
                    && (_data->terminals->capturePresentation(error) && _data->session->syncAsync(_data->saves, error));
            },
            context == SettingsContext::Terminal ? _data->terminals->selectedWindow() : _data->window.get());
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setProperty("settingsContext", int(context));
        _data->settingsWindow = dialog;
        _data->settingsWindows.insert(context, dialog);
        connect(dialog, &SettingsDialog::closing, this, [this, context, dialog] {
            if (_data->appearancePreview == dialog)
            {
                _data->appearancePreview.clear();
                _applyAppearance();
            }
            if (_data->settingsWindows.value(context) == dialog)
            {
                _data->settingsWindows.remove(context);
            }
            if (_data->settingsWindow == dialog)
            {
                _data->settingsWindow = nullptr;
            }
        });
        const auto terminalId = _data->terminals->selectedTerminal();
        dialog->setTargetCheck([this, context, workspace, session, terminalId, dialog] {
            if (_data->settingsWindows.value(context) != dialog)
            {
                return false;
            }
            if (context == SettingsContext::Application)
            {
                return true;
            }
            if (_data->workspace.get() != workspace)
            {
                return false;
            }
            if (context == SettingsContext::Workspace)
            {
                return true;
            }
            if (_data->session.get() != session)
            {
                return false;
            }
            return context == SettingsContext::Session || _data->terminals->selectedTerminal() == terminalId;
        });
        if (context == SettingsContext::Terminal)
        {
            dialog->setProperty("terminalId", terminalId);
            _data->terminals->observeSettings(*dialog, _data->plugins);
        }
        else
        {
            using Scope        = SettingsLayout::Scope;
            const auto scope   = context == SettingsContext::Application ? Scope::Application :
                                 context == SettingsContext::Workspace   ? Scope::Workspace :
                                                                           Scope::Session;
            auto       target  = context == SettingsContext::Application ? _data->applicationSettings() :
                                 context == SettingsContext::Workspace   ? workspace->settings() :
                                                                           session->settings();
            auto       actions = std::make_shared<Settings>(QString {});
            dialog->observe(
                _data->plugins,
                [scope](const SettingsRegistry& registry) { return registry.resolve().project({scope}); },
                [target, actions, favorites, interfaceDraft](
                    const SettingsRegistry::Binding& b) -> SettingsDialog::Target {
                    if (b.node == "interfaceDraft" && interfaceDraft)
                    {
                        return interfaceDraft->node();
                    }
                    if (b.node == "actions")
                    {
                        return actions->node("");
                    }
                    if (b.node == "favorites" && favorites)
                    {
                        return favorites->node();
                    }
                    if (b.node.startsWith("plugins/"))
                    {
                        return target.node(b.node);
                    }
                    if (b.node.startsWith("settings/"))
                    {
                        return target.node(b.node.mid(9));
                    }
                    return target;
                });
        }
        if (context == SettingsContext::Application || context == SettingsContext::Workspace)
        {
            // Let the editor finish handling input before replacing the style of every widget.
            connect(
                dialog,
                &SettingsDialog::currentDraftChanged,
                dialog,
                [this, dialog] {
                    auto* draft = dialog->isVisible() && dialog->currentPage() == "interface.appearance" ?
                                      dialog->pageModel("interface.appearance") :
                                      nullptr;
                    if (draft && draft->isDirty() && draft->isValid())
                    {
                        _data->appearancePreview = dialog;
                    }
                    else if (_data->appearancePreview == dialog)
                    {
                        _data->appearancePreview.clear();
                    }
                    else
                    {
                        return;
                    }
                    _applyAppearance();
                },
                Qt::QueuedConnection);
            connect(dialog, &SettingsDialog::applied, this, [this, dialog] {
                if (_data->appearancePreview == dialog)
                {
                    _data->appearancePreview.clear();
                }
            });
        }
        connect(dialog, &SettingsDialog::applied, this, &App::_applyConfiguration);
        connect(dialog, &SettingsDialog::applied, this, [this, dialog] {
            for (auto* page : dialog->findChildren<ActionLayoutPage*>())
            {
                page->commitBaseline();
            }
            for (const auto& other : _data->settingsWindows)
            {
                if (other && other != dialog)
                {
                    other->refreshInheritedValues();
                }
            }
        });
        connect(dialog, &SettingsDialog::applied, _data->terminals.get(), &TerminalController::applySettings);
        const auto closeOnScopeChange = [this, dialog, workspace, session, context] {
            if ((context != SettingsContext::Application && _data->workspace.get() != workspace)
                || ((context == SettingsContext::Session || context == SettingsContext::Terminal)
                    && _data->session.get() != session))
            {
                delete dialog;
            }
        };
        connect(this, &App::workspaceChanged, dialog, closeOnScopeChange);
        connect(this, &App::sessionChanged, dialog, closeOnScopeChange);
    }
    _data->settingsWindow->show();
    _data->settingsWindow->raise();
    _data->settingsWindow->activateWindow();
}

PluginHost& App::pluginHost()
{
    return *_data->terminals;
}
PluginManager& App::plugins()
{
    return _data->plugins;
}
bool App::createTerminal(const QString& type, const QVariantMap& settings, const QString& name, QString* error)
{
    return _data->terminals->createTerminal(type, settings, name, error);
}
QStringList App::terminalIds() const
{
    return _data->terminals->terminalIds();
}
QString App::selectedTerminal() const
{
    return _data->terminals->selectedTerminal();
}

void App::_closeSettings(SettingsContext context)
{
    const auto dialog = _data->settingsWindows.take(context);
    delete dialog.data();
}
