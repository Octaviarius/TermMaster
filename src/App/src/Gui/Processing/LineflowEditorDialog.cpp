#include "LineflowEditorDialog.h"

#include "LineflowCanvas.h"
#include "ProcessorCatalogTree.h"
#include "SourceEditorDialog.h"

#include <QAccessible>
#include <QAction>
#include <QComboBox>
#include <QCryptographicHash>
#include <QCursor>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QDrag>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <Termaster/Core/Gui/ToolbarStyle.h>
#include <Termaster/Core/Help/NodeReference.h>
#include <Termaster/Core/Processing/LineflowEndpoint.h>
#include <algorithm>
#include <exception>
#include <stdexcept>

namespace
{
class CatalogList final : public ProcessorCatalogTree
{
public:
    using ProcessorCatalogTree::ProcessorCatalogTree;

protected:
    void startDrag(Qt::DropActions) override
    {
        if (!currentItem() || currentItem()->data(0, Qt::UserRole).toString().isEmpty())
        {
            return;
        }
        auto* mime = new QMimeData;
        mime->setData("application/x-termaster-processor", currentItem()->data(0, Qt::UserRole).toString().toUtf8());
        auto* drag = new QDrag(this);
        drag->setMimeData(mime);
        drag->exec(Qt::CopyAction);
    }
};
QAction* tool(QToolBar* bar, const QString& icon, const QString& text, const QString& name)
{
    auto* action = bar->addAction(Icons::icon(icon), text);
    action->setToolTip(text);
    action->setObjectName(name);
    return action;
}
} // namespace
LineflowEditorDialog::LineflowEditorDialog(QVariantMap             definitions,
                                           ProcessorRegistry&      registry,
                                           SettingsWidgetRegistry& widgets,
                                           Apply                   apply,
                                           QWidget*                parent,
                                           ProcessorFavorites*     favorites) :
    QDialog(parent), _registry(registry), _widgets(widgets), _apply(std::move(apply))
{
    setObjectName("lineflowEditor");
    setWindowTitle(tr("Workspace Lineflow editor"));
    setWindowIcon(Icons::icon("Lineflow"));
    resize(1100, 760);
    _model        = new LineflowEditorModel(std::move(definitions), registry, this);
    auto* layout  = new QVBoxLayout(this);
    auto* heading = new QLabel(tr("Lineflow blocks"), this);
    auto  font    = heading->font();
    font.setPointSizeF(font.pointSizeF() + 3);
    font.setBold(true);
    heading->setFont(font);
    layout->addWidget(heading);
    auto* blockBar = new QToolBar(this);
    ToolbarStyle::install(blockBar);
    blockBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    _blocks = new QComboBox(this);
    _blocks->setObjectName("blockSelector");
    _blocks->setMinimumContentsLength(18);
    _blocks->setMaximumWidth(260);
    blockBar->addWidget(_blocks);
    _topology = new QComboBox(this);
    _topology->setObjectName("blockTopology");
    _topology->addItem(Icons::processorBlock(true, false), "1 × 1", 1);
    _topology->addItem(Icons::processorBlock(true, true), "2 × 2", 2);
    _topology->setItemData(0, tr("One input and one output"), Qt::ToolTipRole);
    _topology->setItemData(1, tr("Paired Rx/Tx flow with shared duplex operations"), Qt::ToolTipRole);
    _topology->setToolTip(tr("Block topology. New blocks use the selected topology."));
    blockBar->addWidget(_topology);
    connect(_topology, &QComboBox::activated, this, [this] {
        if (_updating || _model->selectedBlock().isEmpty())
        {
            return;
        }
        _select();
        QString error;
        _model->setBlockChannels(_model->selectedBlock(), _topology->currentData().toInt(), &error);
        _refreshBlocks();
        _message(error);
    });

    blockBar->addWidget(new QLabel(tr("Group:"), this));
    _groups = new QComboBox(this);
    _groups->setObjectName("blockGroup");
    _groups->setEditable(true);
    _groups->setMinimumContentsLength(14);
    _groups->lineEdit()->setMaxLength(128);
    _groups->lineEdit()->setPlaceholderText(tr("General"));
    blockBar->addWidget(_groups);
    connect(_groups->lineEdit(), &QLineEdit::editingFinished, this, [this] {
        if (_updating)
        {
            return;
        }
        QString error;
        _model->setBlockGroup(_model->selectedBlock(), _groups->currentText(), &error);
        _message(error);
    });
    auto*      addBlock    = tool(blockBar, "plus", tr("Create block"), "addBlock");
    auto*      duplicate   = tool(blockBar, "copy", tr("Duplicate block"), "duplicateBlock");
    auto*      rename      = tool(blockBar, "sliders-horizontal", tr("Rename block"), "renameBlock");
    auto*      removeBlock = tool(blockBar, "trash", tr("Remove block definition; keep references"), "removeBlock");
    auto*      addSource   = tool(blockBar, "Code", tr("Create code processor"), "addCodeflow");
    const auto updateSourceAction = [this, addSource] { addSource->setEnabled(!_registry.sourceKinds().isEmpty()); };
    updateSourceAction();
    connect(&_registry, &ProcessorRegistry::changed, this, updateSourceAction);
    connect(addSource, &QAction::triggered, this, [this] {
        const auto kinds = _registry.sourceKinds();
        if (kinds.size() == 1)
        {
            emit compositionEditorRequested({}, kinds.first());
            return;
        }
        QMenu menu(this);
        for (const auto& kind : kinds)
        {
            const auto tools = _registry.sourceTools(kind);
            if (!tools)
            {
                continue;
            }
            auto* action = menu.addAction(tools->title);
            connect(action, &QAction::triggered, this, [this, kind] { emit compositionEditorRequested({}, kind); });
        }
        if (!menu.isEmpty())
        {
            menu.exec(QCursor::pos());
        }
    });
    layout->addWidget(blockBar);
    _dockHost = new QMainWindow(this);
    _dockHost->setWindowFlags(Qt::Widget);
    _dockHost->setObjectName("lineflowDockHost");
    _dockHost->setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowNestedDocks
                              | QMainWindow::AllowTabbedDocks);
    layout->addWidget(_dockHost, 1);
    _layoutSave = new QTimer(this);
    _layoutSave->setSingleShot(true);
    _layoutSave->setInterval(150);
    connect(_layoutSave, &QTimer::timeout, this, [this] { emit dockLayoutChanged(dockLayout()); });
    connect(this, &QDialog::finished, this, [this] {
        _layoutSave->stop();
        emit dockLayoutChanged(dockLayout());
    });
    auto* center       = new QWidget(_dockHost);
    auto* centerLayout = new QVBoxLayout(center);
    centerLayout->setContentsMargins(0, 0, 0, 0);
    _dockHost->setCentralWidget(center);
    auto* left       = new QWidget(_dockHost);
    auto* leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(6, 6, 6, 6);
    auto* operations = new QToolBar(center);
    ToolbarStyle::install(operations);
    operations->setToolButtonStyle(Qt::ToolButtonIconOnly);
    auto* add    = tool(operations, "arrow-right", tr("Insert selected processor"), "addOperation");
    auto* remove = tool(operations, "trash", tr("Remove selected operation"), "removeOperation");
    auto* up     = tool(operations, "chevron-up", tr("Move operation up"), "moveUp");
    auto* down   = tool(operations, "chevron-down", tr("Move operation down"), "moveDown");
    auto* flip   = tool(operations, "rotate-cw", tr("Flip selected duplex operation"), "flipOperation");
    flip->setCheckable(true);
    connect(flip, &QAction::triggered, this, [this](bool checked) {
        const auto index = _tree->currentIndex();
        if (!index.isValid() || index.data(LineflowEditorModel::LinkedRole).toBool()
            || index.data(LineflowEditorModel::InputCountRole).toInt() != 2
            || index.data(LineflowEditorModel::OutputCountRole).toInt() != 2)
        {
            return;
        }
        _select();
        const int row = index.row();
        QString   error;
        if (_model->setNodeFlipped(index.data(LineflowEditorModel::BlockRole).toString(),
                                   index.data(LineflowEditorModel::NodeRole).toString(),
                                   checked,
                                   &error))
        {
            _tree->setCurrentIndex(_model->index(row, 0));
        }
        _message(error);
        _refreshActions();
    });
    centerLayout->addWidget(operations);
    _tree = new LineflowCanvas(*_model, center);
    centerLayout->addWidget(_tree, 1);
    leftLayout->addWidget(new QLabel(tr("Processor catalog"), left));
    _search = new QLineEdit(left);
    _search->setObjectName("catalogSearch");
    _search->setPlaceholderText(tr("Find a processor or reusable block"));
    leftLayout->addWidget(_search);
    _catalog = new CatalogList(left);
    _catalog->setObjectName("processorCatalog");
    _catalog->setFavorites(favorites);
    connect(_catalog, &ProcessorCatalogTree::favoritesChanged, this, &LineflowEditorDialog::_refreshCatalog);
    _catalog->setDragEnabled(true);
    _catalog->setHeaderHidden(true);
    _catalog->setSelectionMode(QAbstractItemView::SingleSelection);
    leftLayout->addWidget(_catalog, 1);
    auto* right       = new QWidget(_dockHost);
    auto* rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(6, 6, 6, 6);
    rightLayout->addWidget(new QLabel(tr("Operation properties"), right));
    auto* nameForm = new QFormLayout;
    nameForm->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    _name = new QLineEdit(right);
    _name->setObjectName("nodeName");
    nameForm->addRow(tr("Name:"), _name);
    rightLayout->addLayout(nameForm);
    _properties = new QWidget(right);
    _properties->setObjectName("nodeProperties");
    _propertyLayout = new QVBoxLayout(_properties);
    _propertyLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(_properties, 1);
    const auto dock = [this](const QString& title, const QString& name, QWidget* content, Qt::DockWidgetArea area) {
        auto* panel = new QDockWidget(title, _dockHost);
        panel->setObjectName(name);
        panel->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
        panel->setAllowedAreas(Qt::AllDockWidgetAreas);
        panel->setWidget(content);
        panel->setMinimumWidth(180);
        content->setMinimumWidth(160);
        panel->installEventFilter(this);
        _dockHost->addDockWidget(area, panel);
        connect(panel, &QDockWidget::dockLocationChanged, this, [this] { _layoutSave->start(); });
        connect(panel, &QDockWidget::topLevelChanged, this, [this] { _layoutSave->start(); });
        return panel;
    };
    auto* paletteDock    = dock(tr("Processors"), "lineflowPaletteDock", left, Qt::LeftDockWidgetArea);
    auto* propertiesDock = dock(tr("Properties"), "lineflowPropertiesDock", right, Qt::RightDockWidgetArea);
    _dockHost->resizeDocks({paletteDock, propertiesDock}, {220, 375}, Qt::Horizontal);
    operations->addSeparator();
    auto* restorePanels = tool(operations,
                               "panels-top-left",
                               tr("Restore palette and properties layout"),
                               "restorePanels");
    connect(restorePanels, &QAction::triggered, this, [this, paletteDock, propertiesDock] {
        paletteDock->setFloating(false);
        propertiesDock->setFloating(false);
        _dockHost->addDockWidget(Qt::LeftDockWidgetArea, paletteDock);
        _dockHost->addDockWidget(Qt::RightDockWidgetArea, propertiesDock);
        _dockHost->resizeDocks({paletteDock, propertiesDock}, {220, 375}, Qt::Horizontal);
        paletteDock->show();
        propertiesDock->show();
        _layoutSave->start();
    });
    _error = new QLabel(this);
    _error->setObjectName("editorError");
    _error->setWordWrap(true);
    _error->setTextFormat(Qt::PlainText);
    layout->addWidget(_error);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Apply | QDialogButtonBox::Close | QDialogButtonBox::Help,
                                         this);
    buttons->button(QDialogButtonBox::Help)->setObjectName("contextualHelp");
    buttons->button(QDialogButtonBox::Help)->setFocusPolicy(Qt::NoFocus);
    buttons->button(QDialogButtonBox::Apply)->setObjectName("applyButton");
    buttons->button(QDialogButtonBox::Close)->setToolTip(tr("Discard unapplied changes and close."));
    layout->addWidget(buttons);
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this] {
        QString error;
        applyDraft(&error);
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::helpRequested, this, &LineflowEditorDialog::helpRequested);
    connect(_blocks, &QComboBox::currentIndexChanged, this, [this] {
        if (_updating)
        {
            return;
        }
        _select();
        _model->setSelectedBlock(_blocks->currentData().toString());
        _tree->expandAll();
        _showProperties({});
    });
    connect(_tree->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& index) {
        if (!_updating && !_resetting)
        {
            _select();
            _showProperties(index);
        }
    });
    connect(_model, &QAbstractItemModel::modelAboutToBeReset, this, [this] {
        _select();
        _resetting = true;
    });
    connect(_model, &QAbstractItemModel::modelReset, this, [this] {
        _resetting = false;
        _showProperties({});
    });
    connect(_tree, &QAbstractItemView::doubleClicked, this, &LineflowEditorDialog::_openComposition);
    connect(_tree, &LineflowCanvas::openComposition, this, &LineflowEditorDialog::_openComposition);
    connect(_tree, &LineflowCanvas::endpointActivated, this, &LineflowEditorDialog::_showEndpoint);
    connect(_catalog, &QTreeWidget::currentItemChanged, this, [this] { _refreshActions(); });
    connect(_catalog, &QTreeWidget::itemDoubleClicked, this, [this] { _addOperation(); });
    connect(_search, &QLineEdit::textChanged, this, [this] { _refreshCatalog(); });
    connect(add, &QAction::triggered, this, &LineflowEditorDialog::_addOperation);
    connect(_name, &QLineEdit::editingFinished, this, &LineflowEditorDialog::_renameOperation);
    connect(addBlock, &QAction::triggered, this, [this] {
        bool       ok   = false;
        const auto name = QInputDialog::getText(this,
                                                tr("Create block"),
                                                tr("Name:"),
                                                QLineEdit::Normal,
                                                _model->defaultBlockName(),
                                                &ok);
        if (!ok)
        {
            return;
        }
        QString error;
        _model->createBlock(name, _topology->currentData().toInt(), &error);
        _message(error);
    });
    connect(duplicate, &QAction::triggered, this, [this] {
        const auto id = _blocks->currentData().toString();
        QString    error;
        _model->duplicateBlock(id, {}, &error);
        _message(error);
    });
    connect(rename, &QAction::triggered, this, [this] {
        const auto id   = _blocks->currentData().toString();
        bool       ok   = false;
        const auto name = QInputDialog::getText(this,
                                                tr("Rename block"),
                                                tr("Name:"),
                                                QLineEdit::Normal,
                                                _model->blockName(id),
                                                &ok);
        if (ok)
        {
            QString error;
            _model->renameBlock(id, name, &error);
            _message(error);
        }
    });
    connect(removeBlock, &QAction::triggered, this, [this] {
        QString error;
        _model->removeBlock(_blocks->currentData().toString(), &error);
        _message(error);
    });
    connect(remove, &QAction::triggered, this, [this] {
        const auto index = _tree->currentIndex();
        if (!index.isValid() || index.data(LineflowEditorModel::LinkedRole).toBool())
        {
            return;
        }
        const auto key = index.data(LineflowEditorModel::BlockRole).toString() + '\n'
                       + index.data(LineflowEditorModel::NodeRole).toString();
        _drafts.erase(key);
        QString error;
        _model->removeNode(index.data(LineflowEditorModel::BlockRole).toString(),
                           index.data(LineflowEditorModel::NodeRole).toString(),
                           &error);
        _message(error);
    });
    const auto move = [this](int offset) {
        const auto index = _tree->currentIndex();
        if (!index.isValid() || index.data(LineflowEditorModel::LinkedRole).toBool())
        {
            return;
        }
        QString   error;
        const int row = index.row() + offset;
        if (_model->moveNode(_model->selectedBlock(), index.row(), row, &error))
        {
            _tree->setCurrentIndex(_model->index(row, 0));
        }
        _message(error);
    };
    connect(up, &QAction::triggered, this, [move] { move(-1); });
    connect(down, &QAction::triggered, this, [move] { move(1); });
    connect(_model, &LineflowEditorModel::rejected, this, &LineflowEditorDialog::_message);
    connect(_model, &LineflowEditorModel::draftChanged, this, [this] {
        _refreshBlocks();
        _refreshCatalog();
        _tree->expandAll();
    });
    connect(&_registry, &ProcessorRegistry::changed, this, [this] {
        _refreshCatalog();
        _clearProperties();
        _showProperties(_tree->currentIndex());
    });
    _refreshBlocks();
    _refreshCatalog();
    _showProperties({});
    _tree->expandAll();
}
LineflowEditorDialog::~LineflowEditorDialog()
{
    emit dockLayoutChanged(dockLayout());
    for (const auto& editor : std::as_const(_codeEditors))
    {
        delete editor.data();
    }
    _clearProperties();
}
void LineflowEditorDialog::setVisible(bool visible)
{
    if (visible && !_geometryInitialized)
    {
        _geometryInitialized = true;
        auto* target         = parentWidget() ? parentWidget()->screen() : QGuiApplication::primaryScreen();
        if (target && minimumSize() != maximumSize())
        {
            const auto available = target->availableGeometry().size() - QSize(40, 80);
            resize(size().boundedTo(available).expandedTo(minimumSizeHint()));
        }
    }

    QDialog::setVisible(visible);
}

LineflowEditorModel& LineflowEditorDialog::model()
{
    return *_model;
}

void LineflowEditorDialog::setWorkspaceDirectory(QString directory)
{
    _workspaceDirectory = std::move(directory);
    for (const auto& editor : std::as_const(_codeEditors))
    {
        if (editor)
        {
            editor->setWorkspaceDirectory(_workspaceDirectory);
        }
    }
}
bool LineflowEditorDialog::selectBlock(const QString& id)
{
    const int index = _blocks->findData(id);
    if (index < 0)
    {
        if (!_model->blockIds().contains(id))
        {
            return false;
        }
        _select();
        _model->setSelectedBlock(id);
        _refreshBlocks();
        return true;
    }
    _select();
    _blocks->setCurrentIndex(index);
    return true;
}

void LineflowEditorDialog::_openComposition(const QModelIndex& index)
{
    const auto kind   = index.data(LineflowEditorModel::CompositionKindRole).toString();
    const auto target = index.data(LineflowEditorModel::CatalogIdRole).toString();
    if (kind.isEmpty() || target.isEmpty())
    {
        return;
    }
    if (kind == "inline-source")
    {
        _openInlineCode(index);
        return;
    }
    if ((kind == "lineflow" || kind == "tap") && selectBlock(target))
    {
        return;
    }
    emit compositionEditorRequested(target, kind);
}

void LineflowEditorDialog::_openInlineCode(const QModelIndex& index)
{
    const auto block      = index.data(LineflowEditorModel::BlockRole).toString();
    const auto name       = index.data(LineflowEditorModel::NodeRole).toString();
    const auto target     = index.data(LineflowEditorModel::CatalogIdRole).toString();
    const auto sourceKind = _registry.sourceKind(target);
    const auto tools      = _registry.sourceTools(sourceKind);
    if (!tools)
    {
        return;
    }
    if (index.data(LineflowEditorModel::LinkedRole).toBool())
    {
        if (selectBlock(block))
        {
            for (int row = 0; row < _model->rowCount(); ++row)
            {
                const auto owned = _model->index(row, 0);
                if (owned.data(LineflowEditorModel::NodeRole).toString() == name)
                {
                    _tree->setCurrentIndex(owned);
                    _openInlineCode(owned);
                    return;
                }
            }
        }
        return;
    }
    const auto key = block + '\n' + name;
    if (const auto existing = _codeEditors.value(key))
    {
        existing->show();
        existing->raise();
        existing->activateWindow();
        return;
    }
    const auto original = _model->node(block, name).value("configuration").toMap();
    const int  channels = _model->processorShape(target).first;
    auto       expected = std::make_shared<QVariantMap>(original);
    auto*      editor   = new SourceEditorDialog(
        tools->inlineDefinition(key, name, channels, original),
        tools,
        _registry,
        _widgets,
        [this, block, name, target, expected, tools](const QVariantMap&, const QVariantMap& candidate, QString* error) {
            const auto current = _model->node(block, name);
            if (current.value("type").toString() != target || current.value("configuration").toMap() != *expected)
            {
                if (error)
                {
                    *error = tr("The source operation was removed, renamed or changed. Reopen its editor.");
                }
                return false;
            }
            auto       configuration = *expected;
            const auto replacement   = tools->inlineConfiguration(candidate);
            for (auto it = replacement.cbegin(); it != replacement.cend(); ++it)
            {
                configuration.insert(it.key(), it.value());
            }
            if (!_model->setNodeConfiguration(block, name, configuration, error))
            {
                return false;
            }
            *expected = configuration;
            return true;
        },
        this);
    editor->setObjectName("inlineSourceEditor");
    editor->setInlineMode(channels);
    editor->setWorkspaceDirectory(_workspaceDirectory);
    editor->setDefinitions(_model->definitions());
    editor->setAttribute(Qt::WA_DeleteOnClose);
    _codeEditors.insert(key, editor);
    editor->show();
}

void LineflowEditorDialog::_showEndpoint(const QString& name)
{
    if ((name != "@initial" && name != "@final") || _model->selectedBlock().isEmpty())
    {
        return;
    }
    _select();
    _clearProperties();
    _active.clear();
    const auto block    = _model->selectedBlock();
    const auto key      = block + '\n' + name;
    const int  channels = _model->blockChannels(block);
    _name->setText(channels == 2 ? (name == "@initial" ? tr("Device") : tr("Terminal")) :
                                   (name == "@initial" ? tr("Input") : tr("Output")));
    _name->setEnabled(false);
    const bool tap = _model->definitions().value(block).toMap().value("kind").toString() == "tap";
    if (tap && name == "@initial")
    {
        auto* description = new QLabel(tr("Passes incoming packets to the processing line unchanged."), _properties);
        description->setWordWrap(true);
        description->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        _propertyLayout->addWidget(description);
        return;
    }
    ProcessorCatalog::Type metadata;
    metadata.id             = name;
    metadata.settingsSchema = LineflowEndpoint::settingsSchema(channels, channels == 2 && name == "@final");
    metadata.defaults       = LineflowEndpoint::defaults(channels);
    auto it                 = _drafts.find(key);
    if (it == _drafts.end())
    {
        auto draft      = std::make_unique<Draft>();
        draft->block    = block;
        draft->node     = name;
        draft->schema   = std::make_shared<SettingsSchema>(metadata.settingsSchema);
        draft->defaults = std::make_unique<Settings>(QString {});
        draft->defaults->setValue("configuration", metadata.defaults);
        draft->settings = std::make_unique<Settings>(QString {});
        draft->settings->setValue("configuration", _model->node(block, name).value("configuration").toMap());
        draft->form = new SettingsFormModel(draft->schema,
                                            SettingsOverlay(draft->defaults->node("configuration"),
                                                            draft->settings->node("configuration")),
                                            this);
        it          = _drafts.emplace(key, std::move(draft)).first;
    }
    QString error;
    if (!_refreshDraft(*it->second, metadata, &error))
    {
        _message(error);
        return;
    }
    _active           = key;
    auto* description = new QLabel(
        tap ?
            tr("Records the processed copy. The original packet passes through Tap unchanged.") :
        channels == 2 ?
            tr("Device records received Rx and transmitted Tx packets. Terminal records processed Rx and original Tx packets.") :
            tr("Records the packets passing this boundary of the single-line composition."),
        _properties);
    description->setWordWrap(true);
    _propertyLayout->addWidget(description);
    _formWidget = new SettingsFormWidget(*it->second->form, _widgets, _properties);
    _formWidget->setObjectName("endpointSettingsForm");
    _propertyLayout->addWidget(_formWidget);
}

HelpSource::Topic LineflowEditorDialog::helpContext() const
{
    HelpSource::Topic topic;
    topic.id       = "processing.lineflow";
    topic.title    = tr("Lineflow");
    topic.markdown = tr(
        "Build reusable processing blocks by adding catalog processors and connecting their byte-packet "
        "ports. Select an operation or catalog entry to view its parameter reference. Changes remain "
        "drafts until applied.\n\n[First custom processor](help:developer.processor)");

    const auto activeDraft = _drafts.find(_active);
    if (activeDraft != _drafts.end()
        && (activeDraft->second->node == "@initial" || activeDraft->second->node == "@final"))
    {
        topic.id       = "processing.lineflow.endpoint";
        topic.title    = activeDraft->second->node == "@initial" ? tr("Initial boundary") : tr("Final boundary");
        topic.markdown = tr("Packet recording writes bytes at this boundary. Rendered-line recording is available only "
                            "at the actual terminal root's final boundary, after escape processing. Rows are saved "
                            "when they leave the mutable screen; the final screen can optionally be flushed at stop.");
        topic.markdown += "\n\n" + HelpSource::schemaReference(*activeDraft->second->schema);
        return topic;
    }

    const auto  index          = _tree->currentIndex();
    const auto* focused        = focusWidget();
    const bool  paletteFocused = focused && (focused == _catalog || _catalog->isAncestorOf(focused));
    QString     id;
    if (paletteFocused || !index.isValid())
    {
        if (const auto* item = _catalog->currentItem())
        {
            id = item->data(0, Qt::UserRole).toString();
        }
    }
    else
    {
        // Linked nested rows already expose the referenced processor's catalog ID.
        id = index.data(LineflowEditorModel::CatalogIdRole).toString();
    }
    if (id.isEmpty())
    {
        return topic;
    }

    const auto metadata = _registry.type(id);
    topic.id            = "processor." + id;
    topic.title         = metadata ? metadata->title : id;
    if (!metadata)
    {
        topic
            .markdown = tr("The selected processor or reusable block `%1` is currently unavailable in the catalog. "
                           "Its saved configuration is preserved. Enable its provider or open its block definition "
                           "to inspect the available operations.\n\n[First custom processor](help:developer.processor)")
                            .arg(id);
        return topic;
    }

    if (!paletteFocused && index.isValid() && metadata->editor.value("inlineCode").toBool())
    {
        const auto occurrence = _model->node(index.data(LineflowEditorModel::BlockRole).toString(),
                                             index.data(LineflowEditorModel::NodeRole).toString());
        topic.node = NodeReference::describe(_registry, *metadata, occurrence.value("configuration").toMap());
        topic.id   = "inline." + id;
        return topic;
    }
    topic.markdown = tr("## Ports\n\nInputs: %1. Outputs: %2. Each invocation carries one complete byte packet.")
                         .arg(metadata->inputCount)
                         .arg(metadata->outputCount);
    if (!metadata->available)
    {
        topic.markdown.prepend(tr("This processor is unavailable: %1\n\n").arg(metadata->unavailableReason));
    }
    topic.markdown += "\n\n" + HelpSource::schemaReference(metadata->settingsSchema);
    return topic;
}
void LineflowEditorDialog::_message(const QString& message)
{
    _error->setText(message);
    _error->setAccessibleName(message);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (!message.isEmpty() && _error->isVisible() && QAccessible::isActive())
    {
        QAccessibleAnnouncementEvent event(_error, message);
        QAccessible::updateAccessibility(&event);
    }
#endif
}
QByteArray LineflowEditorDialog::dockLayout() const
{
    return _dockHost->saveState(1);
}

bool LineflowEditorDialog::restoreDockLayout(const QByteArray& state)
{
    if (state.isEmpty() || state.size() > 64 * 1024)
    {
        return false;
    }
    return _dockHost->restoreState(state, 1);
}

bool LineflowEditorDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (qobject_cast<QDockWidget*>(watched) && (event->type() == QEvent::Resize || event->type() == QEvent::Move))
    {
        _layoutSave->start();
    }
    return QDialog::eventFilter(watched, event);
}

void LineflowEditorDialog::_refreshBlocks()
{
    const QSignalBlocker blocker(_blocks);
    const QSignalBlocker topologyBlocker(_topology);
    if (!_model->selectedBlock().isEmpty())
    {
        _topology->setCurrentIndex(_topology->findData(_model->blockChannels(_model->selectedBlock())));
    }

    _blocks->clear();
    const QSignalBlocker groupBlocker(_groups);
    _groups->clear();
    QSet<QString> groups;
    for (const auto& definition : _model->definitions())
    {
        const auto value = definition.toMap().value("group").toString();
        if (!value.isEmpty())
        {
            groups.insert(value);
        }
    }
    auto sortedGroups = groups.values();
    sortedGroups.sort(Qt::CaseInsensitive);
    _groups->addItems(sortedGroups);
    _groups->setEditText(_model->blockGroup(_model->selectedBlock()));
    _groups->setEnabled(!_model->selectedBlock().isEmpty());
    for (const auto& id : _model->blockIds())
    {
        const auto editor = _model->definitions().value(id).toMap().value("editor").toMap();
        if (!editor.contains("inlineOwner") || id == _model->selectedBlock())
        {
            _blocks->addItem(_model->blockName(id), id);
        }
    }
    _blocks->setCurrentIndex(_blocks->findData(_model->selectedBlock()));
    _topology->setEnabled(_model->definitions().value(_model->selectedBlock()).toMap().value("kind") != "tap");
    _refreshActions();
}
void LineflowEditorDialog::_refreshCatalog()
{
    const auto    current = _catalog->currentItem() ? _catalog->currentItem()->data(0, Qt::UserRole).toString() :
                                                      QString {};
    QSet<QString> collapsed;
    QSet<QString> seen;
    for (QTreeWidgetItemIterator it(_catalog); *it; ++it)
    {
        if ((*it)->data(0, Qt::UserRole).toString().isEmpty())
        {
            const auto key = (*it)->data(0, Qt::UserRole + 1).toString();
            seen.insert(key);
            if (!(*it)->isExpanded())
            {
                collapsed.insert(key);
            }
        }
    }
    _catalog->clear();
    const auto             definitions = _model->definitions();
    QMap<QString, QString> entries;
    for (const auto& type : _registry.types())
    {
        if (type.origin != "workspace" || definitions.contains(type.id))
        {
            entries.insert(type.id, type.title);
        }
    }
    for (auto it = definitions.cbegin(); it != definitions.cend(); ++it)
    {
        entries.insert(it.key(), it.value().toMap().value("name").toString());
    }
    QMap<QString, QTreeWidgetItem*> roots;
    QMap<QString, QTreeWidgetItem*> subgroups;
    for (const auto& origin : {QStringLiteral("Native"), QStringLiteral("Workspace")})
    {
        auto* root = new QTreeWidgetItem(_catalog, {origin});
        root->setFlags(Qt::ItemIsEnabled);
        root->setData(0, Qt::UserRole + 1, origin);
        auto font = root->font(0);
        font.setBold(true);
        root->setFont(0, font);
        root->setExpanded(!collapsed.contains(origin) || !_search->text().isEmpty());
        roots.insert(origin, root);
    }
    QStringList excluded;
    for (auto it = entries.cbegin(); it != entries.cend(); ++it)
    {
        if (definitions.value(it.key()).toMap().value("editor").toMap().contains("inlineOwner"))
        {
            continue;
        }
        const auto shape     = _model->processorShape(it.key());
        const bool supported = shape.first == shape.second
                            && (shape.first == 1
                                || (shape.first == 2 && _model->blockChannels(_model->selectedBlock()) == 2));
        if (!supported)
        {
            excluded.append(it.key());
            continue;
        }
        const auto type   = _registry.type(it.key());
        const bool local  = definitions.contains(it.key()) || (type && type->origin == "workspace");
        const auto origin = local ? QStringLiteral("Workspace") : QStringLiteral("Native");
        const auto group  = local ? definitions.value(it.key()).toMap().value("group").toString() :
                                    (type ? type->group : QString {});
        const auto label  = group.isEmpty() ? tr("General") : group;
        if (!(origin + ' ' + label + ' ' + it.value() + ' ' + it.key()).contains(_search->text(), Qt::CaseInsensitive))
        {
            continue;
        }
        const auto key    = origin + QChar::Null + label;
        auto*      parent = subgroups.value(key);
        if (!parent)
        {
            parent = new QTreeWidgetItem(roots.value(origin), {label});
            parent->setFlags(Qt::ItemIsEnabled);
            parent->setData(0, Qt::UserRole + 1, key);
            parent->setExpanded((seen.contains(key) && !collapsed.contains(key)) || !_search->text().isEmpty());
            subgroups.insert(key, parent);
        }
        auto* item = new QTreeWidgetItem(parent, {it.value()});
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
        item->setData(0, Qt::UserRole, it.key());
        const auto reason    = _model->unavailableReason(it.key());
        const bool composite = definitions.contains(it.key()) || (type && type->kind != "native");
        item->setIcon(0,
                      !reason.isEmpty() ? Icons::icon("triangle-exclamation-point") :
                                          Icons::processorBlock(composite, shape.first == 2 && shape.second == 2));
        ProcessorCatalogTree::describeTopology(*item,
                                               composite,
                                               shape.first,
                                               shape.second,
                                               reason.isEmpty() ? it.key() : reason);
        if (it.key() == current)
        {
            _catalog->setCurrentItem(item);
        }
    }
    for (auto* root : roots)
    {
        root->setHidden(!_search->text().isEmpty() && root->childCount() == 0);
        root->sortChildren(0, Qt::AscendingOrder);
        for (int index = 0; index < root->childCount(); ++index)
        {
            root->child(index)->sortChildren(0, Qt::AscendingOrder);
        }
    }
    _catalog->prependFavorites(_search->text(), excluded);
}
void LineflowEditorDialog::_clearProperties()
{
    _formWidget = nullptr;
    while (auto* item = _propertyLayout->takeAt(0))
    {
        delete item->widget();
        delete item;
    }
}
void LineflowEditorDialog::_select()
{
    if (_active.isEmpty())
    {
        return;
    }
    const auto it = _drafts.find(_active);
    if (it != _drafts.end())
    {
        QString error;
        _flush(*it->second, &error);
        if (!error.isEmpty())
        {
            _message(error);
        }
    }
}
bool LineflowEditorDialog::_flush(Draft& draft, QString* error)
{
    if (!_model->node(draft.block, draft.node).contains("name"))
    {
        return true;
    }
    if (!draft.form || !draft.form->apply(error))
    {
        return false;
    }
    for (auto& child : draft.children)
    {
        if (!child->form || !child->form->apply(error))
        {
            return false;
        }
        if (child->settings->value("configuration").toMap()
            == draft.settings->value("configuration/" + child->propertyPath).toMap())
        {
            continue;
        }
        if (!draft.settings->setValue("configuration/" + child->propertyPath,
                                      child->settings->value("configuration"),
                                      error))
        {
            return false;
        }
    }
    const bool previous = _updating;
    _updating           = true;
    const bool result   = _model->setNodeConfiguration(draft.block,
                                                       draft.node,
                                                       draft.settings->value("configuration").toMap(),
                                                       error);
    _updating           = previous;
    return result;
}
void LineflowEditorDialog::_showProperties(const QModelIndex& index)
{
    _refreshActions();
    _clearProperties();
    _active.clear();
    _name->setEnabled(false);
    _name->clear();
    if (!index.isValid())
    {
        auto* label = new QLabel(
            tr("Select an operation to edit its settings. Drag catalog entries into the sequence to add operations."),
            _properties);
        label->setWordWrap(true);
        _propertyLayout->addWidget(label);
        _propertyLayout->addStretch();
        return;
    }
    const auto block  = index.data(LineflowEditorModel::BlockRole).toString();
    const auto name   = index.data(LineflowEditorModel::NodeRole).toString();
    const auto node   = _model->node(block, name);
    const auto target = index.data(LineflowEditorModel::CatalogIdRole).toString();
    _name->setText(name);
    const bool linked = index.data(LineflowEditorModel::LinkedRole).toBool();
    _name->setEnabled(!linked);
    auto* info = new QLabel(target, _properties);
    info->setForegroundRole(QPalette::PlaceholderText);
    info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    info->setWordWrap(true);
    _propertyLayout->addWidget(info);
    if (linked || node.contains("reference") || _model->blockIds().contains(target))
    {
        auto* label = new QLabel(
            tr("This is a linked view of a reusable block. Open its definition to edit shared operations."),
            _properties);
        label->setWordWrap(true);
        _propertyLayout->addWidget(label);
        const auto definition = linked ? block : target;
        if (_model->blockIds().contains(definition))
        {
            auto* open = new QPushButton(tr("Open block definition"), _properties);
            connect(open, &QPushButton::clicked, this, [this, definition] {
                _blocks->setCurrentIndex(_blocks->findData(definition));
            });
            _propertyLayout->addWidget(open);
        }
        _propertyLayout->addStretch();
        return;
    }
    const auto metadata = _registry.type(target);
    if (!metadata || !metadata->available)
    {
        auto* label = new QLabel(metadata ? metadata->unavailableReason :
                                            tr("Processor is unavailable. Its saved configuration is preserved."),
                                 _properties);
        label->setWordWrap(true);
        _propertyLayout->addWidget(label);
        _propertyLayout->addStretch();
        return;
    }
    if (!_registry.sourceKind(target).isEmpty() && metadata->editor.value("inlineCode").toBool())
    {
        auto* explanation
            = new QLabel(tr("Source and parameters belong to this operation. Apply the diagram to save them."),
                         _properties);
        explanation->setWordWrap(true);
        _propertyLayout->addWidget(explanation);
        auto* open = new QPushButton(tr("Edit source…"), _properties);
        open->setObjectName("editSourceCode");
        open->setIcon(Icons::icon("Code"));
        connect(open, &QPushButton::clicked, this, [this, block, name] {
            if (_model->selectedBlock() != block)
            {
                return;
            }
            for (int row = 0; row < _model->rowCount(); ++row)
            {
                const auto item = _model->index(row, 0);
                if (item.data(LineflowEditorModel::NodeRole).toString() == name)
                {
                    _openInlineCode(item);
                    return;
                }
            }
        });
        _propertyLayout->addWidget(open);
        _propertyLayout->addStretch();
        return;
    }
    const auto key = block + '\n' + name;
    auto       it  = _drafts.find(key);
    if (it == _drafts.end())
    {
        try
        {
            auto draft      = std::make_unique<Draft>();
            draft->block    = block;
            draft->node     = name;
            draft->schema   = std::make_shared<SettingsSchema>(metadata->settingsSchema);
            draft->defaults = std::make_unique<Settings>(QString {});
            draft->defaults->setValue("configuration", metadata->defaults);
            draft->settings = std::make_unique<Settings>(QString {});
            draft->settings->setValue("configuration", node.value("configuration").toMap());
            const SettingsOverlay overlay(draft->defaults->node("configuration"),
                                          draft->settings->node("configuration"));
            draft->form = new SettingsFormModel(draft->schema, overlay, this);
            it          = _drafts.emplace(key, std::move(draft)).first;
        }
        catch (const std::exception& exception)
        {
            _message(QString::fromUtf8(exception.what()));
            return;
        }
    }
    QString refreshError;
    if (!_refreshDraft(*it->second, *metadata, &refreshError))
    {
        _message(refreshError);
        auto* label = new QLabel(tr("The updated settings descriptor is unavailable. The existing draft is preserved."),
                                 _properties);
        label->setWordWrap(true);
        _propertyLayout->addWidget(label);
        return;
    }
    _active = key;
    try
    {
        if (!it->second->children.empty() || metadata->definition.contains("children")
            || metadata->definition.value("description").toMap().contains("nodes"))
        {
            _refreshChildren(*it->second, target);
        }
        auto* container = new QWidget(_properties);
        auto* sections  = new QVBoxLayout(container);
        sections->setContentsMargins(0, 0, 0, 0);
        _formWidget = new SettingsFormWidget(*it->second->form, _widgets, container);
        _formWidget->setObjectName("nodeSettingsForm");
        sections->addWidget(_formWidget);
        if (!it->second->children.empty() && it->second->schema->fields().isEmpty())
        {
            _formWidget->hide();
        }
        for (const auto& child : it->second->children)
        {
            auto* group  = new QGroupBox(child->propertyTitle, container);
            auto* layout = new QVBoxLayout(group);
            auto* form   = new SettingsFormWidget(*child->form, _widgets, group);
            form->setObjectName("nodeChildSettingsForm/" + child->propertyPath);
            layout->addWidget(form);
            sections->addWidget(group);
        }
        sections->addStretch();
        if (it->second->children.empty())
        {
            _propertyLayout->addWidget(container);
        }
        else
        {
            auto* scroll = new QScrollArea(_properties);
            scroll->setWidgetResizable(true);
            scroll->setWidget(container);
            _propertyLayout->addWidget(scroll);
        }
    }
    catch (const std::exception& exception)
    {
        _message(QString::fromUtf8(exception.what()));
        auto* label = new QLabel(tr("The settings editor is unavailable. Its configuration draft is preserved."),
                                 _properties);
        label->setWordWrap(true);
        _propertyLayout->addWidget(label);
        _propertyLayout->addStretch();
    }
    catch (...)
    {
        _message(tr("The settings editor factory failed."));
    }
}
void LineflowEditorDialog::_addOperation()
{
    if (!_catalog->currentItem() || _catalog->currentItem()->data(0, Qt::UserRole).toString().isEmpty())
    {
        return;
    }
    _select();
    const auto selected = _tree->currentIndex();
    const int  row      = selected.isValid() && !selected.parent().isValid() ? selected.row() + 1 : _model->rowCount();
    QString    error;
    const auto name = _model->insertNode(_model->selectedBlock(),
                                         row,
                                         _catalog->currentItem()->data(0, Qt::UserRole).toString(),
                                         &error);
    _message(error);
    if (!name.isEmpty())
    {
        _tree->setCurrentIndex(_model->index(row, 0));
    }
}
void LineflowEditorDialog::_renameOperation()
{
    const auto index = _tree->currentIndex();
    if (_updating || !index.isValid() || index.data(LineflowEditorModel::LinkedRole).toBool())
    {
        return;
    }
    const auto block = index.data(LineflowEditorModel::BlockRole).toString();
    const auto old   = index.data(LineflowEditorModel::NodeRole).toString();
    const auto name  = _name->text();
    if (old == name)
    {
        return;
    }
    _select();
    const auto key = block + '\n' + old;
    QString    error;
    const int  row = index.row();
    if (_model->renameNode(block, old, name, &error))
    {
        auto item = _drafts.extract(key);
        if (!item.empty())
        {
            item.key()          = block + '\n' + name;
            item.mapped()->node = name;
            _drafts.insert(std::move(item));
        }
        _active = block + '\n' + name;
        _tree->setCurrentIndex(_model->index(row, 0));
    }
    _message(error);
}
bool LineflowEditorDialog::applyDraft(QString* error)
{
    QString local;
    if (!error)
    {
        error = &local;
    }
    error->clear();
    const auto selected      = _tree->currentIndex();
    const auto selectedBlock = selected.data(LineflowEditorModel::BlockRole).toString();
    const auto selectedNode  = selected.data(LineflowEditorModel::NodeRole).toString();
    if (_groups->isEnabled() && !_model->setBlockGroup(_model->selectedBlock(), _groups->currentText(), error))
    {
        _message(tr("Invalid draft — %1").arg(*error));
        return false;
    }
    for (auto& [key, draft] : _drafts)
    {
        if (!_flush(*draft, error))
        {
            _message(tr("Invalid draft — %1").arg(*error));
            return false;
        }
    }
    if (!_model->validate(error))
    {
        _message(tr("Invalid draft — %1").arg(*error));
        return false;
    }
    if (!_apply)
    {
        *error = tr("Workspace persistence is unavailable.");
        _message(tr("Save failed — %1").arg(*error));
        return false;
    }
    const auto result = _apply(_model->baseline(), _model->definitions(), _model->renames(), error);
    if (!result.success)
    {
        _message(error->isEmpty() ? tr("Save failed.") : tr("Save failed — %1").arg(*error));
        return false;
    }
    if (result.definitions)
    {
        _updating = true;
        _active.clear();
        _clearProperties();
        _drafts.clear();
        _model->markApplied(*result.definitions);
        _updating = false;
        _tree->expandAll();
        std::function<QModelIndex(const QModelIndex&)> find = [&](const QModelIndex& parent) -> QModelIndex {
            for (int row = 0; row < _model->rowCount(parent); ++row)
            {
                const auto index = _model->index(row, 0, parent);
                if (index.data(LineflowEditorModel::BlockRole).toString() == selectedBlock
                    && index.data(LineflowEditorModel::NodeRole).toString() == selectedNode)
                {
                    return index;
                }
                const auto child = find(index);
                if (child.isValid())
                {
                    return child;
                }
            }
            return {};
        };
        _tree->setCurrentIndex(find({}));
    }
    else
    {
        _model->markApplied();
    }
    _message(tr("Changes applied."));
    return true;
}

void LineflowEditorDialog::_refreshActions()
{
    const auto index    = _tree->currentIndex();
    const bool editable = index.isValid() && !index.data(LineflowEditorModel::LinkedRole).toBool();
    const bool block    = !_model->selectedBlock().isEmpty();
    const auto enable   = [this](const char* name, bool enabled) {
        if (auto* action = findChild<QAction*>(name))
        {
            action->setEnabled(enabled);
        }
    };
    enable("duplicateBlock", block);
    enable("renameBlock", block);
    enable("removeBlock", block);
    enable("addOperation",
           block && _catalog->currentItem() && !_catalog->currentItem()->data(0, Qt::UserRole).toString().isEmpty());
    enable("removeOperation", editable);
    const bool duplex = editable && index.data(LineflowEditorModel::InputCountRole).toInt() == 2
                     && index.data(LineflowEditorModel::OutputCountRole).toInt() == 2;
    enable("flipOperation", duplex);
    if (auto* flip = findChild<QAction*>("flipOperation"))
    {
        const QSignalBlocker blocker(flip);
        flip->setChecked(duplex && index.data(LineflowEditorModel::FlippedRole).toBool());
    }
    enable("moveUp", editable && index.row() > 0);
    enable("moveDown", editable && index.row() + 1 < _model->rowCount());
}

void LineflowEditorDialog::releaseEditors()
{
    const auto editors = _codeEditors;
    _codeEditors.clear();
    for (const auto& editor : editors)
    {
        delete editor.data();
    }
    _select();
    _clearProperties();
    _active.clear();
    _name->setEnabled(false);
    auto* label = new QLabel(tr("Settings editors were released. Select an operation to reopen its available editor."),
                             _properties);
    label->setWordWrap(true);
    _propertyLayout->addWidget(label);
    _propertyLayout->addStretch();
}

void LineflowEditorDialog::_refreshChildren(Draft& draft, const QString& target)
{
    QString    error;
    const auto properties = _registry.properties(target, {}, draft.settings->value("configuration").toMap(), &error);
    if (!properties)
    {
        throw std::runtime_error(error.toStdString());
    }
    QSet<QString> visible;
    for (const auto& property : *properties)
    {
        if (property.path.isEmpty() || property.settingsSchema.isEmpty())
        {
            continue;
        }
        auto schema = std::make_shared<SettingsSchema>(property.settingsSchema);
        if (schema->fields().isEmpty())
        {
            continue;
        }
        visible.insert(property.path);
        const auto existing = std::find_if(draft.children.begin(), draft.children.end(), [&](const auto& child) {
            return child->propertyPath == property.path;
        });
        if (existing != draft.children.end())
        {
            ProcessorCatalog::Type metadata;
            metadata.settingsSchema = property.settingsSchema;
            metadata.defaults       = property.inheritedConfiguration;
            if (!_refreshDraft(**existing, metadata, &error))
            {
                throw std::runtime_error(error.toStdString());
            }
            continue;
        }
        auto child          = std::make_unique<Draft>();
        child->propertyPath = property.path;
        auto labels         = property.path.split('/');
        for (qsizetype i = labels.size() - 2; i >= 0; i -= 2)
        {
            if (labels[i] == "children")
            {
                labels.removeAt(i);
            }
        }
        child->propertyTitle = labels.join(" / ");
        child->schema        = std::move(schema);
        child->defaults      = std::make_unique<Settings>(QString {});
        child->settings      = std::make_unique<Settings>(QString {});
        const auto local     = draft.settings->value("configuration/" + property.path).toMap();
        if (!child->defaults->setValue("configuration", property.inheritedConfiguration, &error)
            || !child->settings->setValue("configuration", local, &error))
        {
            throw std::runtime_error(error.toStdString());
        }
        child->form = new SettingsFormModel(child->schema,
                                            SettingsOverlay(child->defaults->node("configuration"),
                                                            child->settings->node("configuration")),
                                            this);
        draft.children.push_back(std::move(child));
    }
    std::erase_if(draft.children, [&](const auto& child) { return !visible.contains(child->propertyPath); });
}

bool LineflowEditorDialog::_refreshDraft(Draft& draft, const ProcessorCatalog::Type& metadata, QString* error)
{
    const auto fingerprint = QCryptographicHash::hash(metadata.settingsSchema + '\0'
                                                          + QJsonDocument::fromVariant(metadata.defaults)
                                                                .toJson(QJsonDocument::Compact),
                                                      QCryptographicHash::Sha256);
    if (draft.fingerprint == fingerprint)
    {
        return true;
    }
    try
    {
        auto schema   = std::make_shared<SettingsSchema>(metadata.settingsSchema);
        auto settings = std::make_unique<Settings>(QString {});
        if (!settings->setValue("configuration", draft.settings->value("configuration"), error))
        {
            return false;
        }
        QVariantMap values;
        QStringList removed;
        for (const auto& field : draft.schema->fields())
        {
            if (draft.form->isActive(field.key) && draft.form->hasOverride(field.key))
            {
                values.insert(field.settingsPath, draft.form->value(field.key));
            }
            else
            {
                removed.append(field.settingsPath);
            }
        }
        auto target = settings->node("configuration");
        if (!target.applyValues(values, removed, error))
        {
            return false;
        }
        auto defaults = std::make_unique<Settings>(QString {});
        if (!defaults->setValue("configuration", metadata.defaults, error))
        {
            return false;
        }
        const SettingsOverlay overlay(defaults->node("configuration"), target);
        auto*                 form = new SettingsFormModel(schema, overlay, this);
        delete draft.form.data();
        draft.form        = form;
        draft.settings    = std::move(settings);
        draft.defaults    = std::move(defaults);
        draft.schema      = std::move(schema);
        draft.fingerprint = fingerprint;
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
