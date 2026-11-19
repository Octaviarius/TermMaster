#include "TerminalProcessingPanel.h"

#include "../../Processing/TerminalProcessing.h"
#include "../../Terminal/ProcessingRouter.h"
#include "../Processing/LineflowEditorDialog.h"
#include "../Processing/ProcessorSelector.h"
#include "../Processing/SourceEditorDialog.h"

#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
#include <Termaster/Core/Gui/Settings/SettingsFormModel.h>
#include <Termaster/Core/Gui/Settings/SettingsWidgetRegistry.h>
#include <Termaster/Core/Processing/ProcessorRefactoring.h>
#include <Termaster/Core/Processing/ProcessorRegistry.h>
#include <Termaster/Core/Settings.h>
#include <Termaster/Core/SettingsSchema.h>
#include <exception>

namespace
{
QString stateName(ProcessingRouter::State state)
{
    switch (state)
    {
        case ProcessingRouter::State::Bypass:
            return QObject::tr("Bypass");
        case ProcessingRouter::State::Idle:
            return QObject::tr("Ready");
        case ProcessingRouter::State::Busy:
            return QObject::tr("Busy");
        case ProcessingRouter::State::Cancelling:
            return QObject::tr("Cancelling");
        case ProcessingRouter::State::Failed:
            return QObject::tr("Failed");
    }
    return {};
}
} // namespace

struct TerminalProcessingPanel::NodeDraft
{
    QString                            path;
    QString                            type;
    std::unique_ptr<Settings>          inherited;
    std::unique_ptr<Settings>          local;
    std::unique_ptr<SettingsFormModel> model;
};

TerminalProcessingPanel::TerminalProcessingPanel(ProcessorRegistry&      registry,
                                                 SettingsWidgetRegistry& editors,
                                                 ProcessingRouter&       router,
                                                 QVariantMap             configuration,
                                                 Apply                   apply,
                                                 QWidget*                parent,
                                                 ProcessorFavorites*     favorites) :
    QWidget(parent), _registry(registry), _editors(editors), _router(router), _baseline(configuration),
    _latest(configuration), _draft(std::move(configuration)), _apply(std::move(apply))
{
    setObjectName("terminalProcessing");
    auto* bar = new QHBoxLayout(this);
    bar->setContentsMargins(4, 2, 4, 2);
    _modeSelector = new QComboBox(this);
    _modeSelector->setObjectName("processingMode");
    _modeSelector->addItem(tr("Bypass"), "bypass");
    _modeSelector->addItem(tr("Lineflow"), "lineflow");
    _modeSelector->setToolTip(tr("Terminal processing"));
    bar->addWidget(_modeSelector);
    _selector = new ProcessorSelector(this, favorites);
    _selector->setObjectName("lineflowProcessor");
    _selector->setMaximumWidth(440);
    _selector->setMinimumContentsLength(18);
    _selector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    _selector->setToolTip(tr("Receive and transmit Lineflow diagram"));
    bar->addWidget(_selector, 1);
    _selector->setTopology(2);
    _selector->setInplaceAvailable(true);
    _inplaceButton = new QToolButton(this);
    _inplaceButton->setObjectName("lineflowInplace");
    _inplaceButton->setIcon(Icons::icon("Lineflow"));
    _inplaceButton->setToolTip(tr("Edit terminal-local Inplace diagram"));
    bar->addWidget(_inplaceButton);
    connect(_inplaceButton, &QToolButton::clicked, this, &TerminalProcessingPanel::_editInplace);
    connect(_modeSelector, &QComboBox::activated, this, [this] {
        if (_updating)
        {
            return;
        }
        QString error;
        if (!_flush(&error))
        {
            _properties->show();
            _error->setText(error);
            const QSignalBlocker blocker(_modeSelector);
            _modeSelector->setCurrentIndex(_modeSelector->findData(TerminalProcessing::mode(_draft)));
            return;
        }
        const auto selected = _modeSelector->currentData().toString();
        _draft.insert("mode", selected);
        if (selected == "lineflow" && _draft.value("lineflow").toMap().isEmpty())
        {
            _draft.insert("lineflow",
                          QVariantMap {
                              {"type", "@inplace"}
            });
        }
        _mode(selected);
        _catalog();
        _showProperties();
        applyDraft(&error);
    });
    connect(_selector, &QComboBox::activated, this, [this] {
        QString error;
        if (!_flush(&error))
        {
            _error->setText(error);
            _catalog();
            return;
        }
        const auto id = _selector->currentData().toString();
        if (_draft.value("lineflow").toMap().value("type").toString() != id)
        {
            _draft.insert("lineflow",
                          QVariantMap {
                              {"type", id}
            });
        }
        _draft.insert("mode", "lineflow");
        _mode("lineflow");
        _showProperties();
        applyDraft(&error);
    });
    auto* toggle = new QToolButton(this);
    toggle->setObjectName("processingPropertiesToggle");
    toggle->setIcon(Icons::icon("sliders-horizontal"));
    toggle->setToolTip(tr("Processing properties"));
    toggle->setCheckable(true);
    bar->addWidget(toggle);
    bar->addStretch();

    _properties = new QWidget(parent);
    _properties->setObjectName("processingProperties");
    _properties->setMinimumWidth(300);
    auto* layout = new QVBoxLayout(_properties);
    layout->setContentsMargins(6, 4, 6, 4);
    _table = new QTreeWidget(_properties);
    _table->setObjectName("processingPropertyTable");
    _table->setHeaderLabels({tr("Parameter"), tr("Value")});
    _table->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    _table->setIndentation(0);
    _table->setItemsExpandable(false);
    _table->setExpandsOnDoubleClick(false);
    _table->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    _table->setColumnCount(2);
    _table->setSortingEnabled(false);
    _table->setRootIsDecorated(false);
    _table->setSelectionMode(QAbstractItemView::NoSelection);
    _table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    auto* folds = new QHBoxLayout;
    folds->addStretch();
    for (const bool expand : {false, true})
    {
        auto* button = new QToolButton(_properties);
        button->setObjectName(expand ? "processingExpandAll" : "processingCollapseAll");
        button->setIcon(Icons::icon(expand ? "chevron-down" : "chevron-up"));
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setToolTip(expand ? tr("Expand all properties") : tr("Collapse all properties"));
        folds->addWidget(button);
        connect(button, &QToolButton::clicked, _table, [this, expand] {
            if (expand)
            {
                _table->expandAll();
            }
            else
            {
                _table->collapseAll();
            }
        });
    }
    layout->addLayout(folds);
    layout->addWidget(_table, 1);
    _status = new QLabel(_properties);
    _status->setObjectName("processingDiagnostics");
    _status->setTextFormat(Qt::PlainText);
    _status->setWordWrap(true);
    layout->addWidget(_status);
    _error = new QLabel(_properties);
    _error->setObjectName("processingError");
    _error->setTextFormat(Qt::PlainText);
    _error->setWordWrap(true);
    layout->addWidget(_error);
    auto* buttons = new QHBoxLayout;
    auto* revert  = new QPushButton(tr("Revert"), _properties);
    revert->setObjectName("revertProcessing");
    _applyButton = new QPushButton(tr("Apply"), _properties);
    _applyButton->setObjectName("applyProcessing");
    buttons->addStretch();
    buttons->addWidget(revert);
    buttons->addWidget(_applyButton);
    layout->addLayout(buttons);
    _properties->hide();
    _properties->installEventFilter(this);
    connect(toggle, &QToolButton::toggled, _properties, &QWidget::setVisible);
    connect(toggle, &QToolButton::toggled, this, [this](bool visible) {
        if (visible && _propertiesPending)
        {
            _showProperties();
        }
    });
    connect(revert, &QPushButton::clicked, this, [this] {
        _clearRows();
        _nodes.clear();
        _baseline = _latest;
        _draft    = _baseline;
        _mode(TerminalProcessing::mode(_draft));
        _catalog();
        _showProperties();
    });
    connect(_applyButton, &QPushButton::clicked, this, [this] {
        QString error;
        applyDraft(&error);
    });
    connect(&_registry, &ProcessorRegistry::changed, this, [this] {
        _catalog();
        bool dirty = _draft != _baseline;
        for (const auto& node : _nodes)
        {
            dirty |= node->model->isDirty();
        }
        if (!dirty)
        {
            _showProperties();
        }
        else
        {
            _error->setText(tr("Catalog changed. Apply validates the current processor definitions."));
        }
    });
    auto* diagnostics = new QTimer(this);
    diagnostics->setInterval(200);
    connect(diagnostics, &QTimer::timeout, this, [this] {
        if (_properties && _properties->isVisible())
        {
            _diagnostics();
        }
    });
    diagnostics->start();
    _mode(TerminalProcessing::mode(_draft));
    _catalog();
    _showProperties();
    _diagnostics();
}

TerminalProcessingPanel::~TerminalProcessingPanel()
{
    for (const auto& editor : _codeEditors)
    {
        if (editor)
        {
            editor->releaseEditors();
            delete editor.data();
        }
    }
    if (_inplaceEditor)
    {
        _inplaceEditor->releaseEditors();
        delete _inplaceEditor.data();
    }
    for (auto* timer : findChildren<QTimer*>())
    {
        timer->stop();
    }
    delete _properties.data();
}

QWidget* TerminalProcessingPanel::propertiesWidget() const
{
    return _properties;
}

void TerminalProcessingPanel::setConfiguration(const QVariantMap& configuration)
{
    _latest = configuration;
    if (_baseline == configuration)
    {
        return;
    }
    bool dirty = _draft != _baseline;
    for (const auto& node : _nodes)
    {
        dirty |= node->model->isDirty();
    }
    if (dirty)
    {
        _error->setText(tr("Terminal settings changed. Revert the draft before editing again."));
        return;
    }
    _baseline = configuration;
    _draft    = configuration;
    _mode(TerminalProcessing::mode(_draft));
    _catalog();
    _showProperties();
}

void TerminalProcessingPanel::setWorkspaceDirectory(QString directory)
{
    _workspaceDirectory = std::move(directory);
    if (_inplaceEditor)
    {
        _inplaceEditor->setWorkspaceDirectory(_workspaceDirectory);
    }
    for (const auto& editor : _codeEditors)
    {
        if (editor)
        {
            editor->setWorkspaceDirectory(_workspaceDirectory);
        }
    }
}

void TerminalProcessingPanel::releaseEditors()
{
    for (const auto& editor : _codeEditors)
    {
        if (editor)
        {
            editor->releaseEditors();
            delete editor.data();
        }
    }
    _codeEditors.clear();
    if (_inplaceEditor)
    {
        _inplaceEditor->releaseEditors();
        delete _inplaceEditor.data();
    }
    QString error;
    if (!_flush(&error))
    {
        throw std::runtime_error(("Cannot release invalid processing settings: " + error).toStdString());
    }
    _clearRows();
    _nodes.clear();
    _propertiesPending = true;
}

bool TerminalProcessingPanel::applyDraft(QString* error)
{
    QString message;
    if (_latest != _baseline)
    {
        message = tr("Terminal settings changed. Revert the draft before applying.");
    }
    else if (_flush(&message))
    {
        if (_draft.value("lineflow").toMap().value("type") == "@inplace")
        {
            auto diagrams = _draft.value("inplace").toMap();
            diagrams.insert("lineflow", TerminalProcessing::diagram(_draft));
            _draft.insert("inplace", diagrams);
        }
        if (_draft == _baseline)
        {
            return true;
        }
        const QPointer<TerminalProcessingPanel> self(this);
        auto                                    apply    = _apply;
        const auto                              baseline = _baseline;
        const auto                              draft    = _draft;
        const bool                              accepted = apply(baseline, draft, &message);
        if (!self)
        {
            return false;
        }
        if (!accepted && message.isEmpty())
        {
            message = tr("Cannot apply processing settings.");
        }
    }
    if (!message.isEmpty())
    {
        _properties->show();
        _error->setText(message);
        if (error)
        {
            *error = message;
        }
        return false;
    }
    _baseline = _draft;
    _latest   = _baseline;
    _catalog();
    _showProperties();
    return true;
}

bool TerminalProcessingPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == _properties && event->type() == QEvent::Show && _propertiesPending)
    {
        _showProperties();
    }

    if (event->type() == QEvent::Resize || event->type() == QEvent::Show || event->type() == QEvent::StyleChange
        || event->type() == QEvent::FontChange)
    {
        const auto reset  = _resetControls.value(watched);
        auto*      widget = qobject_cast<QWidget*>(watched);
        if (reset && widget && widget->height() > 0)
        {
            reset->setFixedHeight(SettingsFieldEditor::controlVisualHeight(widget));
            const int iconHeight = std::min(14, std::max(1, reset->height() - 4));
            reset->setIconSize(QSize(iconHeight, iconHeight));
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TerminalProcessingPanel::_clearRows()
{
    _resetControls.clear();
    for (QTreeWidgetItemIterator it(_table); *it; ++it)
    {
        auto*      item = *it;
        const auto key  = item->data(0, Qt::UserRole).toString();
        if (!key.isEmpty())
        {
            _expansion.insert(key, item->isExpanded());
        }
        for (int column = 0; column < _table->columnCount(); ++column)
        {
            if (auto* widget = _table->itemWidget(item, column))
            {
                for (auto* child : widget->findChildren<QObject*>())
                {
                    QObject::disconnect(child, nullptr, this, nullptr);
                }
                _table->removeItemWidget(item, column);
                delete widget;
            }
        }
    }
    _table->clear();
}

void TerminalProcessingPanel::_mode(const QString& mode)
{
    const bool enabled = mode == "lineflow";
    _updating          = true;
    _modeSelector->setCurrentIndex(_modeSelector->findData(mode));
    _updating = false;
    _selector->setVisible(enabled);
    _inplaceButton->setVisible(enabled);
}

void TerminalProcessingPanel::_catalog()
{
    QList<ProcessorCatalog::Type> diagrams;
    QStringList                   excluded;
    for (const auto& type : _registry.types())
    {
        if (type.inputCount == 2 && type.outputCount == 2)
        {
            diagrams.append(type);
        }
        else
        {
            excluded.append(type.id);
        }
    }
    _selector->setCatalog(diagrams, _draft.value("lineflow").toMap().value("type").toString(), excluded);
}

void TerminalProcessingPanel::_editInplace()
{
    if (_inplaceEditor)
    {
        _inplaceEditor->raise();
        _inplaceEditor->activateWindow();
        return;
    }
    QString error;
    if (!_flush(&error))
    {
        _error->setText(error);
        _properties->show();
        return;
    }

    const auto                              key  = QStringLiteral("lineflow");
    const auto                              root = TerminalProcessing::rootId();
    const QPointer<TerminalProcessingPanel> self(this);
    auto*                                   editor = new LineflowEditorDialog(
        TerminalProcessing::diagram(_draft),
        _registry,
        _editors,
        [self, key, root](const QVariantMap&                        original,
                          const QVariantMap&                        definitions,
                          const QList<LineflowEditorModel::Rename>& renames,
                          QString*                                  error) -> LineflowEditorDialog::ApplyResult {
            if (!self)
            {
                return false;
            }
            auto       scope    = self->_registry.scoped(definitions, error);
            const auto metadata = scope ? scope->type(root) : std::nullopt;
            if (!self)
            {
                return false;
            }
            const int channels = 2;
            if (!metadata || metadata->inputCount != channels || metadata->outputCount != channels)
            {
                if (error && error->isEmpty())
                {
                    *error = QObject::tr("The Inplace root must retain its %1 \u00d7 %1 topology").arg(channels);
                }
                return false;
            }
            if (TerminalProcessing::diagram(self->_draft) != original)
            {
                if (error)
                {
                    *error = QObject::tr("The Inplace diagram changed concurrently");
                }
                return false;
            }

            auto selection = self->_draft.value(key).toMap();
            selection.insert("type", root);
            const QVariantMap objects {
                {"terminal", QVariantMap {{"settings", QVariantMap {{"processing", QVariantMap {{key, selection}}}}}}}
            };
            const auto transformed = ProcessorRefactoring::transform(original, definitions, renames, objects, error);
            if (!transformed)
            {
                return false;
            }
            selection = transformed->sessionObjects.value("terminal")
                            .toMap()
                            .value("settings")
                            .toMap()
                            .value("processing")
                            .toMap()
                            .value(key)
                            .toMap();
            selection.insert("type", "@inplace");
            const auto previous = self->_draft;
            auto       diagrams = previous.value("inplace").toMap();
            diagrams.insert(key, transformed->definitions);
            self->_draft.insert("inplace", diagrams);
            self->_draft.insert(key, selection);
            self->_clearRows();
            self->_nodes.clear();
            const bool accepted = self->applyDraft(error);
            if (!self)
            {
                return false;
            }
            if (!accepted)
            {
                self->_draft = previous;
                self->_catalog();
                self->_showProperties();
                return false;
            }
            return {true, transformed->definitions};
        },
        this);
    editor->setWorkspaceDirectory(_workspaceDirectory);
    editor->setObjectName("inplaceLineflowEditor");
    editor->setWindowTitle(tr("Inplace \u00b7 %1").arg(key));
    connect(editor,
            &LineflowEditorDialog::compositionEditorRequested,
            this,
            &TerminalProcessingPanel::compositionEditorRequested);
    editor->setAttribute(Qt::WA_DeleteOnClose);
    editor->model().setSelectedBlock(root);
    _inplaceEditor = editor;
    editor->show();
}

bool TerminalProcessingPanel::_flush(QString* error)
{
    auto selection = _draft.value(QStringLiteral("lineflow")).toMap();
    auto overrides = selection.value("overrides").toMap();
    for (const auto& node : _nodes)
    {
        if (!node->model->apply(error))
        {
            return false;
        }
        const auto local = node->local->values();
        if (node->path.isEmpty())
        {
            overrides = local;
        }
        else if (local.isEmpty())
        {
            overrides.remove(node->path);
        }
        else
        {
            overrides.insert(node->path, local);
        }
    }
    if (!selection.isEmpty())
    {
        if (overrides.isEmpty())
        {
            selection.remove("overrides");
        }
        else
        {
            selection.insert("overrides", overrides);
        }
        _draft.insert(QStringLiteral("lineflow"), selection);
    }
    return true;
}

void TerminalProcessingPanel::_showProperties()
{
    const QPointer<TerminalProcessingPanel> self(this);
    _clearRows();
    _nodes.clear();
    _propertiesPending = true;
    if (_properties->isHidden())
    {
        return;
    }
    _propertiesPending = false;
    _error->clear();
    const auto selection = _draft.value(QStringLiteral("lineflow")).toMap();
    auto       id        = selection.value("type").toString();
    if (id.isEmpty())
    {
        return;
    }
    QString                            error;
    std::unique_ptr<ProcessorRegistry> scope;
    auto*                              registry = &_registry;
    if (id == "@inplace")
    {
        const auto key = QStringLiteral("lineflow");
        scope          = _registry.scoped(TerminalProcessing::diagram(_draft), &error);
        if (!self)
        {
            return;
        }
        if (!scope)
        {
            _error->setText(error);
            return;
        }
        registry = scope.get();
        id       = TerminalProcessing::rootId();
    }
    const auto properties = registry->properties(id,
                                                 selection.value("configuration").toMap(),
                                                 selection.value("overrides").toMap(),
                                                 &error);
    if (!properties)
    {
        _error->setText(error);
        return;
    }
    try
    {
        QHash<QString, QTreeWidgetItem*> branches;
        const auto                       metadata     = registry->type(id);
        const auto                       selectionKey = selection.value("type").toString();
        auto branch = [&](QTreeWidgetItem* parent, const QString& key, const QString& title) {
            if (auto* existing = branches.value(key))
            {
                return existing;
            }
            auto* item = new QTreeWidgetItem(parent);
            item->setData(0, Qt::AccessibleTextRole, title);
            const auto stableKey = selectionKey + "/" + key;
            item->setData(0, Qt::UserRole, stableKey);
            item->setExpanded(_expansion.value(stableKey, true));
            item->setFirstColumnSpanned(true);
            auto* headerCell    = new QWidget(_table);
            auto  headerPalette = headerCell->palette();
            headerPalette.setBrush(QPalette::Window, palette().alternateBase());
            headerCell->setPalette(headerPalette);
            headerCell->setBackgroundRole(QPalette::Window);
            headerCell->setAutoFillBackground(true);
            item->setBackground(0, palette().alternateBase());
            auto* headerLayout = new QHBoxLayout(headerCell);
            headerLayout->setContentsMargins(0, 0, 0, 0);
            auto* section = new QToolButton(headerCell);
            headerLayout->addWidget(section, 0, Qt::AlignLeft);
            headerLayout->addStretch();
            section->setAutoRaise(true);
            section->setObjectName("processingSection_" + key);
            QStringList captions {title};
            for (auto* ancestor = parent; ancestor && ancestor != _table->invisibleRootItem();
                 ancestor       = ancestor->parent())
            {
                captions.prepend(ancestor->data(0, Qt::AccessibleTextRole).toString());
            }
            section->setText(captions.join(" / "));
            section->setToolTip(section->text());
            section->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            section->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
            section->setArrowType(item->isExpanded() ? Qt::DownArrow : Qt::RightArrow);
            auto font = section->font();
            font.setBold(true);
            section->setFont(font);
            headerCell->ensurePolished();
            section->ensurePolished();
            headerLayout->activate();
            item->setSizeHint(0, headerCell->sizeHint());
            _table->setItemWidget(item, 0, headerCell);
            connect(section, &QToolButton::clicked, _table, [item] { item->setExpanded(!item->isExpanded()); });
            const auto update = [section, item](QTreeWidgetItem* changed) {
                if (changed == item)
                {
                    section->setArrowType(item->isExpanded() ? Qt::DownArrow : Qt::RightArrow);
                }
            };
            connect(_table, &QTreeWidget::itemExpanded, section, update);
            connect(_table, &QTreeWidget::itemCollapsed, section, update);
            branches.insert(key, item);
            return item;
        };
        auto* root = _table->invisibleRootItem();
        if (properties->size() == 1 && properties->first().path.isEmpty())
        {
            root = branch(root, "block:", metadata ? metadata->title : id);
        }
        branches.insert("block:", root);
        for (const auto& property : *properties)
        {
            auto*      header = root;
            QString    path;
            const auto segments = property.path.split('/', Qt::SkipEmptyParts);
            for (const auto& segment : segments)
            {
                path             = path.isEmpty() ? segment : path + "/" + segment;
                const auto title = segment == "@initial" || segment == "@final" ? property.title : segment;
                header           = branch(header, "block:" + path, title);
            }
            header->setToolTip(0, property.path + "\n" + property.type);
            if (property.settingsSchema.isEmpty())
            {
                continue;
            }
            auto node                 = std::make_unique<NodeDraft>();
            node->path                = property.path;
            node->type                = property.type;
            node->inherited           = std::make_unique<Settings>(QString {});
            node->local               = std::make_unique<Settings>(QString {});
            const auto overrides      = selection.value("overrides").toMap();
            const auto inheritedBytes = node->inherited->serializedContent(property.inheritedConfiguration, &error);
            const auto localBytes     = node->local->serializedContent(property.path.isEmpty() ?
                                                                           overrides :
                                                                           overrides.value(property.path).toMap(),
                                                                       &error);
            if (!inheritedBytes || !localBytes || !node->inherited->replaceSerialized(*inheritedBytes, &error)
                || !node->local->replaceSerialized(*localBytes, &error))
            {
                throw std::runtime_error(error.toStdString());
            }
            auto schema = std::make_shared<SettingsSchema>(property.settingsSchema);
            node->model = std::make_unique<SettingsFormModel>(schema,
                                                              SettingsOverlay(node->inherited->node({}),
                                                                              node->local->node({})));
            auto* model = node->model.get();
            _nodes.push_back(std::move(node));
            if (!registry->sourceKind(property.type).isEmpty()
                && registry->type(property.type)->editor.value("inlineCode").toBool())
            {
                const auto metadata = registry->type(property.type);
                const int  channels = metadata ? metadata->inputCount : 1;
                auto*      editItem = new QTreeWidgetItem(header);
                auto*      edit     = new QPushButton(tr("Edit source\u2026"), _table);
                edit->setObjectName("editSourceCode_" + property.path);
                edit->ensurePolished();
                editItem->setFirstColumnSpanned(true);
                editItem->setSizeHint(0, edit->sizeHint());
                _table->setItemWidget(editItem, 0, edit);
                connect(edit,
                        &QPushButton::clicked,
                        this,
                        [this,
                         path  = property.path,
                         type  = property.type,
                         title = property.title,
                         channels,
                         configuration = property.configuration] {
                            _editInline(path, type, title, channels, configuration);
                        });
            }
            QHash<QString, QTreeWidgetItem*> groups;
            groups.insert({}, header);
            auto groupBranch = [&](const QString& id, const QString& title) {
                auto*      parent   = header;
                const auto ids      = id.split('/', Qt::SkipEmptyParts);
                auto       captions = title.split('/', Qt::SkipEmptyParts);
                if (captions.size() <= 1)
                {
                    captions = ids;
                    if (!captions.isEmpty() && !title.isEmpty())
                    {
                        captions.last() = title;
                    }
                }
                QString groupPath;
                for (qsizetype index = 0; index < captions.size(); ++index)
                {
                    const auto segment = ids.size() == captions.size() ? ids[index] : captions[index];
                    groupPath          = groupPath.isEmpty() ? segment : groupPath + "/" + segment;
                    parent             = branch(parent, "group:" + property.path + ":" + groupPath, captions[index]);
                }
                if (!captions.isEmpty())
                {
                    parent->setData(0, Qt::AccessibleTextRole, captions.last());
                }
                groups.insert(id, parent);
                return parent;
            };
            for (const auto& group : schema->groups())
            {
                groupBranch(group.id, group.title);
            }
            for (const auto& field : schema->fields())
            {
                auto*      parent   = groups.contains(field.group) ? groups.value(field.group) :
                                                                     groupBranch(field.group, field.group);
                const auto captions = (field.title.isEmpty() ? field.key : field.title).split('/', Qt::SkipEmptyParts);
                QString    captionPath;
                for (qsizetype index = 0; index + 1 < captions.size(); ++index)
                {
                    captionPath += "/" + captions[index];
                    parent       = branch(parent,
                                          "caption:" + property.path + ":" + field.group + ":" + captionPath,
                                          captions[index]);
                }
                auto* fieldItem = new QTreeWidgetItem(parent, {captions.isEmpty() ? field.key : captions.last()});
                fieldItem->setTextAlignment(0, Qt::AlignRight | Qt::AlignVCenter);
                fieldItem->setToolTip(0, field.description);
                auto* cell   = new QWidget(_table);
                auto* layout = new QHBoxLayout(cell);
                layout->setContentsMargins(2, 1, 2, 1);
                auto* editor = _editors.create(field, cell);
                editor->setObjectName(property.path + "/" + field.key);
                editor->setValue(model->value(field.key));
                editor->setEnabled(!field.readOnly);
                auto* reset = new QToolButton(cell);
                reset->setObjectName("reset_" + property.path + "/" + field.key);
                reset->setIcon(Icons::icon("undo-2", QColor("#33200c")));
                reset->setToolTip(tr("Inherited: %1").arg(model->inheritedValue(field.key).toString()));
                reset->setStyleSheet(
                    "QToolButton { background: #f0a13b; border: 1px solid #b87522; border-radius: 3px; }");
                auto*      control       = editor->primaryControl();
                const auto controlHeight = SettingsFieldEditor::controlVisualHeight(control,
                                                                                    control->sizeHint().height());
                reset->setFixedSize(20, controlHeight > 0 ? controlHeight : fontMetrics().height() + 6);
                control->installEventFilter(this);
                _resetControls.insert(control, reset);
                reset->setVisible(model->hasOverride(field.key));
                const bool compact = editor->sizePolicy().horizontalPolicy() == QSizePolicy::Maximum;
                layout->addWidget(editor, compact ? 0 : 1);
                layout->addWidget(reset, 0, Qt::AlignVCenter);
                if (compact)
                {
                    layout->addStretch();
                }
                cell->ensurePolished();
                for (auto* child : cell->findChildren<QWidget*>())
                {
                    child->ensurePolished();
                }
                layout->activate();
                const auto preferred = cell->sizeHint().expandedTo(cell->minimumSizeHint());
                cell->setMinimumHeight(preferred.height());
                fieldItem->setSizeHint(0,
                                       QSize(_table->fontMetrics().horizontalAdvance(fieldItem->text(0)) + 8,
                                             preferred.height()));
                fieldItem->setSizeHint(1, preferred);
                _table->setItemWidget(fieldItem, 1, cell);
                fieldItem->setHidden(!model->isActive(field.key));
                connect(model, &SettingsFormModel::validationChanged, cell, [model, fieldItem, key = field.key] {
                    fieldItem->setHidden(!model->isActive(key));
                });
                connect(editor, &SettingsFieldEditor::valueChanged, this, [this, editor, model, field, reset] {
                    if (_updating)
                    {
                        return;
                    }
                    model->setInputError(field.key, editor->inputError());
                    if (editor->hasAcceptableInput())
                    {
                        model->setValue(field.key, editor->value());
                    }
                    reset->setVisible(model->hasOverride(field.key));
                    _error->setText(model->isValid() ? QString {} : tr("Invalid value: %1").arg(field.title));
                });
                connect(editor, &SettingsFieldEditor::validationChanged, this, [editor, model, field] {
                    model->setInputError(field.key, editor->inputError());
                });
                connect(reset, &QToolButton::clicked, this, [this, model, editor, reset, field] {
                    model->removeValue(field.key);
                    _updating = true;
                    editor->setValue(model->value(field.key));
                    _updating = false;
                    model->setInputError(field.key, editor->inputError());
                    reset->hide();
                });
            }
        }
        _table->doItemsLayout();
    }
    catch (const std::exception& exception)
    {
        _clearRows();
        _nodes.clear();
        _error->setText(QString::fromUtf8(exception.what()));
    }
}

void TerminalProcessingPanel::_editInline(const QString&     path,
                                          const QString&     type,
                                          const QString&     title,
                                          int                channels,
                                          const QVariantMap& configuration)
{
    QString error;
    if (!_flush(&error))
    {
        _error->setText(error);
        return;
    }
    NodeDraft* target = nullptr;
    for (const auto& node : _nodes)
    {
        if (node->path == path && node->type == type)
        {
            target = node.get();
        }
    }
    if (!target)
    {
        _error->setText(tr("The source occurrence is no longer selected."));
        return;
    }
    auto          expected  = std::make_shared<QVariantMap>(target->local->values());
    const auto    inherited = target->inherited->values();
    const QString selection = _draft.value("lineflow").toMap().value("type").toString();
    QVariantMap   effective = configuration;
    for (auto it = expected->begin(); it != expected->end(); ++it)
    {
        effective.insert(it.key(), it.value());
    }
    const auto tools = _registry.sourceTools(_registry.sourceKind(type));
    if (!tools)
    {
        return;
    }
    const auto definition = tools->inlineDefinition("terminal-inline-" + path, title, channels, effective);
    const QPointer<TerminalProcessingPanel> self(this);
    auto*                                   editor = new SourceEditorDialog(
        definition,
        tools,
        _registry,
        _editors,
        [self, path, type, selection, expected, inherited, tools](const QVariantMap&,
                                                                  const QVariantMap& candidate,
                                                                  QString*           error) {
            if (!self)
            {
                return false;
            }
            if (self->_latest != self->_baseline || TerminalProcessing::mode(self->_draft) != "lineflow"
                || self->_draft.value("lineflow").toMap().value("type").toString() != selection)
            {
                if (error)
                {
                    *error = QObject::tr("The terminal processing selection changed concurrently.");
                }
                return false;
            }
            if (!self->_flush(error))
            {
                return false;
            }
            NodeDraft* target = nullptr;
            for (const auto& node : self->_nodes)
            {
                if (node->path == path && node->type == type)
                {
                    target = node.get();
                }
            }
            if (!target || target->local->values() != *expected || target->inherited->values() != inherited)
            {
                if (error)
                {
                    *error = QObject::tr("The source occurrence changed or was removed.");
                }
                return false;
            }
            const auto changes = tools->inlineConfiguration(candidate);
            if (!target->local->applyValues(changes, {}, error))
            {
                return false;
            }
            *expected = target->local->values();
            if (!self->_flush(error))
            {
                return false;
            }
            self->_showProperties();
            return true;
        },
        this);
    editor->setInlineMode(channels);
    editor->setWorkspaceDirectory(_workspaceDirectory);
    editor->setObjectName("terminalInlineSourceEditor");
    editor->setAttribute(Qt::WA_DeleteOnClose);
    _codeEditors.append(editor);
    editor->show();
}

void TerminalProcessingPanel::_diagnostics()
{
    QStringList text;
    QStringList detail;
    for (int index = 0; index < 2; ++index)
    {
        const auto value = _router.diagnostics(index == 0 ? ProcessingRouter::Direction::Rx :
                                                            ProcessingRouter::Direction::Tx);
        const auto title = index == 0 ? tr("Rx") : tr("Tx");
        text.append(tr("%1: %2").arg(title, stateName(value.state)));
        detail.append(tr("%1 queue: %2 B, %3 chunks").arg(title).arg(value.pendingBytes).arg(value.pendingChunks));
        detail.append(tr("%1: accepted %2 B, forwarded %3 B, failures %4")
                          .arg(title)
                          .arg(value.acceptedBytes)
                          .arg(value.forwardedBytes)
                          .arg(value.failures));
        if (!value.lastError.isEmpty())
        {
            detail.append(title + ": " + value.lastError);
        }
    }
    _status->setText(text.join(QStringLiteral("  \u00b7  ")));
    _status->setToolTip(detail.join('\n'));
}
