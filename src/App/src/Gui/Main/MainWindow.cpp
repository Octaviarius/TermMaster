#include "MainWindow.h"

#include "../../ApplicationElevation.h"
#include "../Terminal/TerminalTabGroup.h"
#include "../Terminal/TerminalWorkspace.h"
#include "../Workspace/WorkspacePage.h"

#include <QAction>
#include <QCoreApplication>
#include <QEvent>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabWidget>
#include <QToolBar>
#include <Termaster/Core/Gui/Action/MenuActionContainer.h>
#include <Termaster/Core/Gui/ToolbarStyle.h>
#include <memory>

MainWindow::MainWindow(QWidget* parent) :
    QMainWindow(parent), _mainMenu(menuBar()), _toolbar(new QToolBar(tr("Main"), this))
{
    setObjectName("mainWindow");
    _refreshTitle();
    resize(1000, 650);

    _workspacePage     = new WorkspacePage(this);
    _terminalWorkspace = new TerminalWorkspace(this);
    connect(_terminalWorkspace, &TerminalWorkspace::activated, this, [this](TerminalTabGroup* group) {
        _activeGroup = group;
    });
    _central = new QStackedWidget(this);
    _central->addWidget(_workspacePage);
    _central->addWidget(_terminalWorkspace);
    setCentralWidget(_central);

    connect(_workspacePage, &WorkspacePage::openRequested, this, &MainWindow::openWorkspaceRequested);
    connect(_workspacePage, &WorkspacePage::createRequested, this, &MainWindow::createWorkspaceRequested);
    connect(_workspacePage, &WorkspacePage::openSessionRequested, this, &MainWindow::openSessionRequested);
    connect(_workspacePage, &WorkspacePage::createSessionRequested, this, &MainWindow::createSessionRequested);

    _createMenus();
    _toolbar.toolbar()->setIconSize(QSize(24, 24));
    _toolbar.toolbar()->setToolButtonStyle(Qt::ToolButtonIconOnly);
    addToolBar(_toolbar.toolbar());
    ToolbarStyle::install(_toolbar.toolbar());
    _toolbar.toolbar()->setVisible(false);
    _toolbar.toolbar()->toggleViewAction()->setVisible(MainToolbarEnabled);
    _toolbar.toolbar()->toggleViewAction()->setEnabled(MainToolbarEnabled);
}

MainWindow::~MainWindow()
{
    disconnect(_terminalWorkspace, nullptr, this, nullptr);
}

MenubarActionContainer& MainWindow::mainMenu()
{
    return _mainMenu;
}

ToolbarActionContainer& MainWindow::toolbar()
{
    return _toolbar;
}

TerminalWorkspace& MainWindow::terminalWorkspace()
{
    return *_terminalWorkspace;
}

QTabWidget& MainWindow::terminalTabs()
{
    return _terminalWorkspace->initialGroup()->tabs();
}

void MainWindow::setWorkspace(const QString& name, const QString& file)
{
    _workspaceName = name;
    _refreshTitle();
    _workspacePage->setWorkspace(name, file);

    bool hasTerminals = false;
    for (auto* group : _terminalWorkspace->groups())
    {
        if (group->tabs().count() > 0)
        {
            hasTerminals = true;
            break;
        }
    }
    showTerminals(hasTerminals);
}

void MainWindow::showWorkspaceChoice(const QString& error)
{
    _workspaceName.clear();
    _sessionName.clear();
    _refreshTitle();
    _workspacePage->showChoice(error);
    showTerminals(false);
}

void MainWindow::setSession(const QString& name, const QString& file, int objects, int links)
{
    _sessionName = name;
    _refreshTitle();
    _workspacePage->setSession(name, file, objects, links);
}

void MainWindow::setTerminalTab(int            index,
                                const QString& title,
                                const QString& detail,
                                const QIcon&   typeIcon,
                                const QIcon&   statusIcon)
{
    _terminalWorkspace->initialGroup()->setTabPresentation(index, title, detail, typeIcon, statusIcon);
}

void MainWindow::showTerminals(bool visible)
{
    _central->setCurrentWidget(visible ? static_cast<QWidget*>(_terminalWorkspace) : _workspacePage);
}

void MainWindow::showMessage(const QString& message)
{
    if (auto* group = _messageGroup())
    {
        group->statusBar().showMessage(message);
    }
    else
    {
        _workspacePage->showMessage(message);
    }
}

QString MainWindow::message() const
{
    if (auto* group = _messageGroup())
    {
        return group->statusBar().currentMessage();
    }
    return _workspacePage->message();
}

bool MainWindow::event(QEvent* event)
{
    // QMainWindow status tips must not recreate a window-wide status surface.
    return event->type() == QEvent::StatusTip || QMainWindow::event(event);
}

TerminalTabGroup* MainWindow::_messageGroup() const
{
    if (_central->currentWidget() != _terminalWorkspace)
    {
        return nullptr;
    }
    if (_activeGroup && _activeGroup->window() == this && _activeGroup->tabs().count() > 0)
    {
        return _activeGroup;
    }
    for (auto* group : _terminalWorkspace->groups())
    {
        if (group->tabs().count() > 0)
        {
            return group;
        }
    }
    return nullptr;
}

void MainWindow::_createMenus()
{
    _mainMenu.addGroup("main");
    const auto menu = [this](const QString& id, const QString& title, const QStringList& groups) {
        auto item = std::make_unique<MenuActionContainer>(id, title);
        for (const auto& group : groups)
        {
            item->addGroup(group);
        }
        _mainMenu.addMenu(item.get(), "main");
        item.release();
    };
    menu("file", tr("&File"), {"workspace", "settings", "recent", "application"});
    auto* file   = _mainMenu.findMenu("/file");
    auto  recent = std::make_unique<MenuActionContainer>("recentWorkspaces", tr("Recent &workspaces"));
    recent->addGroup("entries");
    file->addMenu(recent.get(), "recent");
    recent.release();
    menu("edit", tr("&Edit"), {"history", "clipboard", "selection"});
    menu("view", tr("V&iew"), {"panels", "terminal", "window"});
    menu("session", tr("&Session"), {"session", "recent", "settings"});
    auto recentSessions = std::make_unique<MenuActionContainer>("recentSessions", tr("Recent &sessions"));
    recentSessions->addGroup("entries");
    _mainMenu.findMenu("/session")->addMenu(recentSessions.get(), "recent");
    recentSessions.release();
    menu("terminal", tr("&Terminal"), {"create", "connection", "management", "output", "settings", "allConnections"});
    menu("tools", tr("&Tools"), {"management"});
    menu("help", tr("&Help"), {"documentation", "about"});
    _toolbar.addGroup("terminalCreation");
}

void MainWindow::_refreshTitle()
{
    QStringList parts;
    for (const auto& name : {_workspaceName, _sessionName})
    {
        if (!name.isEmpty())
        {
            parts.append(name);
        }
    }
    if (parts.isEmpty())
    {
        parts.append(QCoreApplication::applicationName());
    }
#ifdef Q_OS_WIN
    const auto privilege = ApplicationElevation::level();
    if (privilege == ApplicationElevation::Level::Administrator)
    {
        parts.append(tr("[Administrator]"));
    }
    else if (privilege == ApplicationElevation::Level::Unknown)
    {
        parts.append(tr("[Privilege unknown]"));
    }
#endif
    setWindowTitle(parts.join(" / "));
}
