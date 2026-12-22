#pragma once
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <Termaster/Core/ActionLayouts.h>
#include <Termaster/Core/Plugin/PluginHost.h>
#include <Termaster/Core/Processing/Processor.h>
#include <Termaster/Core/SettingsOverlay.h>
#include <array>
#include <functional>
#include <map>
#include <optional>

class MainWindow;
class SaveQueue;
class ActionContainer;
class QMainWindow;
class DetachedTerminalWindow;
class ProcessorRegistry;
class ProcessorFavorites;
class CommandRegistry;
class SettingsWidgetRegistry;
class SettingsSchema;
class Session;
class Workspace;
class SettingsDialog;
class PluginManager;
class SettingsRegistry;
class CommandEditor;
class TerminalDisplay;
class QAction;
class QToolButton;
class QTabWidget;
class TerminalTabGroup;
class TerminalWorkspace;

/** GUI-thread runtime owner. Session definitions survive closed views and module unload. */
class TerminalController final : public QObject, public PluginHost
{
    Q_OBJECT
public:
    TerminalController(MainWindow&                             window,
                       CommandRegistry&                        commands,
                       ActionLayouts&                          layouts,
                       std::function<QVariant(const QString&)> layoutValue,
                       SettingsWidgetRegistry&                 editors,
                       std::function<Workspace*()>             workspace,
                       std::function<void()>                   closeSettings,
                       std::function<void()>                   showSettings,
                       QObject*                                parent = nullptr);
    ~TerminalController() override;
    Q_DISABLE_COPY_MOVE(TerminalController)

    void                    setAdministratorLaunch(std::function<bool(const QString&, QString*)> launch);
    bool                    resumeConsole(const QString& id, QString* error);
    bool                    canRelaunch(QString* error) const;
    void                    setSaveQueue(SaveQueue& queue);
    void                    setProcessorRegistry(ProcessorRegistry& registry);
    void                    setProcessorFavorites(ProcessorFavorites& favorites);
    void                    setSession(Session* session);
    void                    closeAll();
    void                    drainIdleViews(std::function<void()> finished);
    TerminalTabGroup*       terminalGroup(const QString& id) const;
    bool                    moveTerminal(const QString&    id,
                                         TerminalTabGroup* target,
                                         Qt::Edge          edge  = Qt::Edge(0),
                                         int               index = -1,
                                         QString*          error = nullptr);
    bool                    moveGroup(TerminalTabGroup* source,
                                      TerminalTabGroup* destination,
                                      Qt::Edge          edge  = Qt::Edge(0),
                                      QString*          error = nullptr);
    bool                    detachGroup(TerminalTabGroup* group, QString* error = nullptr);
    bool                    returnWindow(DetachedTerminalWindow* window, QString* error = nullptr);
    bool                    detachTerminal(const QString& id, QString* error = nullptr);
    bool                    attachTerminal(const QString& id, QString* error = nullptr);
    DetachedTerminalWindow* detachedWindow(const QString& id) const;
    QWidget*                selectedWindow() const;
    bool                    capturePresentation(QString* error = nullptr);
    bool                    createTerminal(const QString&     type,
                                           const QVariantMap& overrides,
                                           const QString&     name,
                                           QString*           error = nullptr);
    QString                 selectedTerminal() const;
    QStringList             terminalIds() const;
    SettingsOverlay         selectedSettings();
    void                    setSettingsRegistry(SettingsRegistry& registry);
    void                    observeSettings(SettingsDialog& dialog, PluginManager& manager);
    bool                    saveSettings(SettingsDialog& dialog, QString* error);
    void                    applySettings();
    Q_SIGNAL void           secondaryMenuCreated(ActionContainer& root);
    Q_SIGNAL void           customizeRequested(const QString& target);
    void                    refreshMainToolbar();
    bool                    controlProcessing(const QString& definition, bool restart, QString* error = nullptr);

    QVariantMap   workspaceSettings() const override;
    void          showMessage(const QString& message) override;
    QObject*      context() override;
    void          registerTerminalType(TerminalType type) override;
    bool          unregisterTerminalType(const QString& type, QString* error = nullptr) override;
    void          registerAction(Action action) override;
    void          unregisterAction(const QString& id) override;
    void          registerEditor(const QString& id, EditorFactory factory) override;
    void          unregisterEditor(const QString& id) override;
    void          showCreateTerminal(const QString& type) override;
    SerialDevice* selectedDevice(const QString& type) override;
    bool          canCreateTerminal() const override;
    bool          connectionRequested(const QString& type) const override;
    bool          hasSelectedTerminal(const QString& type) const override;
    void          connectSelectedTerminal() override;
    void          disconnectSelectedTerminal() override;
    void          closeSelectedTerminal() override;
    void          clearSelectedTerminal() override;
    void          showSelectedTerminalSettings() override;
    void          refreshTerminalActions() override;

    Q_SIGNAL void selectionChanged();
    Q_SIGNAL void compositionEditorRequested(const QString& id, const QString& kind);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Type
    {
        TerminalType                          registration;
        std::shared_ptr<const SettingsSchema> page;
        std::shared_ptr<SettingsSchema>       schema;
        std::shared_ptr<SettingsSchema>       workspaceSchema;
    };
    struct Runtime;
    struct PreparedProcessing
    {
        std::shared_ptr<Processor> processor;
        QVariantMap                lineRecording;
        QStringList                definitions;
    };
    struct ConnectionDraft
    {
        std::shared_ptr<Settings> values;
        QVariantMap               baseline;
        QVariantMap               processing;
    };
    struct RegisteredAction
    {
        Action            registration;
        QPointer<QAction> action;
        ActionContainer*  menu = nullptr;
    };
    QPointer<SaveQueue>                           _saveQueue;
    MainWindow&                                   _window;
    CommandRegistry&                              _commands;
    ActionLayouts&                                _layouts;
    std::function<QVariant(const QString&)>       _layoutValue;
    mutable QMap<QString, QVariantList>           _resolvedLayouts;
    bool                                          _layoutRefreshPending = false;
    SettingsWidgetRegistry&                       _editors;
    std::function<Workspace*()>                   _workspace;
    std::function<bool(const QString&, QString*)> _administratorLaunch;
    bool                                          _relaunching = false;
    std::function<void()>                         _closeSettings;
    std::function<void()>                         _showSettings;
    ProcessorRegistry*                            _processors = nullptr;
    QPointer<ProcessorFavorites>                  _processorFavorites;
    Session*                                      _session = nullptr;
    std::shared_ptr<SettingsSchema>               _appearance;
    std::map<QString, Type>                       _types;
    std::map<QString, std::unique_ptr<Runtime>>   _terminals;
    std::map<QString, RegisteredAction>           _actions;
    QHash<QObject*, QSet<int>>                    _shortcutReleases;
    QPointer<TerminalDisplay>                     _shortcutCandidate;
    int                                           _shortcutCandidateKey = 0;
    QPointer<SettingsDialog>                      _creation;
    SettingsRegistry*                             _settingsRegistry = nullptr;
    QHash<SettingsDialog*, ConnectionDraft>       _connectionDrafts;

    int                                      _batchDepth            = 0;
    bool                                     _batchSelectionChanged = false;
    QPointer<QWidget>                        _batchSelected;
    QList<QPair<QPointer<QTabWidget>, bool>> _batchTabs;

    std::optional<QString>                      _commandTarget;
    bool                                        _movingHost        = false;
    bool                                        _refreshingActions = false;
    QString                                     _focusedTerminal;
    bool                                        _layoutRestored = false;
    QList<QPointer<DetachedTerminalWindow>>     _windows;
    QHash<QString, QString>                     _placements;
    QHash<QWidget*, QPointer<TerminalTabGroup>> _focusedGroups;

    void                      _wireWorkspace(TerminalWorkspace& workspace);
    void                      _wireGroup(TerminalTabGroup* group);
    void                      _refreshGroupControls(TerminalTabGroup* group);
    void                      _refreshWindowActions(DetachedTerminalWindow* window);
    DetachedTerminalWindow*   _createWindow(const QString& id = {}, int number = 0);
    void                      _restoreLayout();
    void                      _cleanupGroups();
    TerminalTabGroup*         _findGroup(const QString& id) const;
    QList<TerminalWorkspace*> _workspaces() const;
    QVariantList              _surfaceGroups(const QString& target) const;
    void                      _setupLayouts();
    std::shared_ptr<void>     _placeActions(const QString&     owner,
                                            const QString&     target,
                                            const QString&     group,
                                            const QStringList& ids) override;
    void                      _customizeOn(QWidget* widget, const QString& target);
    void                      _showGroupMenu(const QString& id,
                                             const QPoint&  position,
                                             const QString& target = QStringLiteral("context/terminal-tab"));

    Runtime*                          _current() const;
    QString                           _mainTerminalId() const;
    void                              _focusChanged();
    void                              _triggerAction(const QString& command, const QString& target, QWidget* window);
    void                              _refreshHostActions(const QString& id);
    bool                              _actionChecked(const QString& command, const Runtime* terminal) const;
    bool                              _activeWindow() const;
    bool                              _materialize(const QString&   id,
                                                   QString*         error,
                                                   TerminalDisplay* display = nullptr,
                                                   CommandEditor*   editor  = nullptr);
    std::unique_ptr<Runtime>          _prepareTerminal(const QString&   id,
                                                       QString*         error,
                                                       TerminalDisplay* retainedDisplay = nullptr,
                                                       CommandEditor*   retainedEditor  = nullptr);
    void                              _bindTerminal(Runtime& prepared);
    void                              _publishTerminal(std::unique_ptr<Runtime> terminal);
    void                              _restore();
    bool                              _rememberTabOrder(QString* error = nullptr, const QString& pending = {});
    void                              _registerAction(Action action, ActionContainer* menu);
    void                              _beginBatch();
    void                              _endBatch();
    std::optional<PreparedProcessing> _prepareProcessing(const QVariantMap& configuration, QString* error);
    bool                              _applyProcessing(const QString&     id,
                                                       const QVariantMap& baseline,
                                                       const QVariantMap& configuration,
                                                       QString*           error);
    bool                              _configureProcessing(Runtime& terminal, QString* error);
    void    _setLineRecorder(Runtime& terminal, const QVariantMap& configuration, bool replace = false);
    void    _stopLineRecorder(Runtime& terminal);
    void    _close(const QString& id, bool preservePlacement = false);
    int     _connectionTargetCount(bool requested) const;
    QString _bulkLabel(const QString& id) const;
    void    _setAllConnections(bool requested);
    void    _setConnectionRequested(QString id, bool requested, bool restoring = false);
    void    _changed(const QString& id);
    void    _showTerminalMessage(const QString& id, const QString& message);
    QString _mainParameter(const Runtime& terminal, const QVariantMap& transport) const;
    void    _attemptConnection(const QString& id);
    bool    _validate(const Type& type, SettingsOverlay settings, QString* error) const;
    std::shared_ptr<SettingsSchema> _appearanceSchema();
};
