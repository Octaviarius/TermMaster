#include "SettingsDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScreen>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTreeView>
#include <QVBoxLayout>
#include <QWindow>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
#include <Termaster/Core/Gui/Settings/SettingsFormModel.h>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <Termaster/Core/Gui/Settings/SettingsWidgetRegistry.h>
#include <Termaster/Core/Plugin/PluginManager.h>
#include <stdexcept>

SettingsDialog::SettingsDialog(SettingsWidgetRegistry&       registry,
                               std::function<bool(QString*)> persist,
                               QWidget* parent) : QDialog(parent), _registry(registry), _persist(std::move(persist))
{
    setObjectName("settingsDialog");
    setWindowTitle(tr("Settings"));
    auto* layout     = new QVBoxLayout(this);
    auto* body       = new QHBoxLayout;
    auto* navigation = new QWidget(this);
    navigation->setMinimumWidth(200);
    navigation->setMaximumWidth(280);
    navigation->resize(240, 600);
    auto* navigationLayout = new QVBoxLayout(navigation);
    navigationLayout->setContentsMargins(0, 0, 0, 0);
    _search = new QLineEdit(navigation);
    _search->setObjectName("settingsSearch");
    _search->setPlaceholderText(tr("Search settings..."));
    _search->setClearButtonEnabled(true);
    navigationLayout->addWidget(_search);
    _tree = new QTreeView(navigation);
    _tree->setObjectName("settingsTree");
    _tree->setHeaderHidden(true);
    _tree->setIconSize(QSize(SettingsWidgetRegistry::iconSize, SettingsWidgetRegistry::iconSize));
    _tree->setUniformRowHeights(true);
    _tree->setIndentation(18);
    _tree->setStyleSheet(
        "QTreeView::item { padding: 5px 3px; } QTreeView::item:selected { background: palette(highlight); color: palette(highlighted-text); }");
    _tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    _treeModel = new QStandardItemModel(this);
    _filter    = new QSortFilterProxyModel(this);
    _filter->setSourceModel(_treeModel);
    _filter->setFilterRole(SearchRole);
    _filter->setFilterCaseSensitivity(Qt::CaseInsensitive);
    _filter->setRecursiveFilteringEnabled(true);
    _filter->setAutoAcceptChildRows(true);
    _tree->setModel(_filter);
    navigationLayout->addWidget(_tree);
    body->addWidget(navigation);
    _stack = new QStackedWidget(this);
    _stack->setObjectName("settingsPages");
    _stack->setMinimumWidth(480);
    _empty = new QLabel(tr("No matching settings."), _stack);
    static_cast<QLabel*>(_empty)->setAlignment(Qt::AlignCenter);
    _stack->addWidget(_empty);
    body->addWidget(_stack, 1);
    layout->addLayout(body, 1);
    _error = new QLabel(this);
    _error->setObjectName("settingsError");
    _error->setTextFormat(Qt::PlainText);
    _error->setWordWrap(true);
    layout->addWidget(_error);
    _buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel
                                        | QDialogButtonBox::Help,
                                    this);
    _buttons->button(QDialogButtonBox::Help)->setObjectName("contextualHelp");
    _buttons->button(QDialogButtonBox::Help)->setFocusPolicy(Qt::NoFocus);
    layout->addWidget(_buttons);
    connect(_buttons, &QDialogButtonBox::accepted, this, [this] {
        if (_apply())
        {
            accept();
        }
    });
    connect(_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(_buttons, &QDialogButtonBox::helpRequested, this, &SettingsDialog::helpRequested);
    connect(_buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this] { _apply(); });
    connect(_search, &QLineEdit::textChanged, this, &SettingsDialog::_filterPages);
    connect(_tree->selectionModel(), &QItemSelectionModel::currentChanged, this, &SettingsDialog::_showSelection);
    _updateButtons();
}

SettingsDialog::~SettingsDialog()
{
    // Unregister the surface before QDialog's destructor changes native focus.
    emit closing();
}

void SettingsDialog::addPage(const QString&                        id,
                             const QString&                        category,
                             const QString&                        title,
                             const QString&                        description,
                             std::shared_ptr<const SettingsSchema> schema,
                             Settings::Node                        target)
{
    _checkPage(id, category, title, schema);
    if (!target.isValid())
    {
        throw std::invalid_argument("Settings page target is invalid");
    }
    _addPage(id, category, title, description, {{}, std::move(schema), std::move(target)});
}

void SettingsDialog::addPage(const QString&                        id,
                             const QString&                        category,
                             const QString&                        title,
                             const QString&                        description,
                             std::shared_ptr<const SettingsSchema> schema,
                             SettingsOverlay                       target)
{
    _checkPage(id, category, title, schema);
    if (!target.isValid())
    {
        throw std::invalid_argument("Settings page target is invalid");
    }
    _addPage(id, category, title, description, {{}, std::move(schema), std::move(target)});
}

void SettingsDialog::addPageVariant(const QString&                        id,
                                    const QString&                        choice,
                                    const QString&                        label,
                                    std::shared_ptr<const SettingsSchema> schema,
                                    SettingsOverlay                       target)
{
    if (choice.trimmed().isEmpty() || label.trimmed().isEmpty() || !schema || !target.isValid())
    {
        throw std::invalid_argument("Settings variants require a choice, label, schema and valid target");
    }
    _registry.checkWidget(schema->widget());
    for (const auto& field : schema->fields())
    {
        _registry.checkWidget(field.widget);
    }
    for (auto& page : _pages)
    {
        if (page.id != id)
        {
            continue;
        }
        if (!page.choices)
        {
            page.choices = new QComboBox(page.widget);
            page.choices->setObjectName(id + ".type");
            page.choices->setAccessibleName(tr("Terminal type"));
            auto* row = new QHBoxLayout;
            row->addWidget(new QLabel(tr("Type"), page.widget));
            row->addWidget(page.choices, 1);
            static_cast<QVBoxLayout*>(page.widget->layout())->insertLayout(2, row);
            page.originalChoice  = choice;
            page.active().choice = choice;
            page.choices->addItem(label, choice);
            connect(page.choices, &QComboBox::currentIndexChanged, this, [this, id] {
                for (auto& item : _pages)
                {
                    if (item.id != id)
                    {
                        continue;
                    }
                    if (auto* form = item.active().form)
                    {
                        form->hide();
                    }
                    item.selected = item.choices->currentIndex();
                    _indexPage(item);
                    break;
                }
                _error->clear();
                _filterPages();
                _updateButtons();
            });
            return;
        }
        if (page.choices->findData(choice) >= 0)
        {
            throw std::invalid_argument("Settings variant choices must be unique");
        }
        page.variants.append({choice, std::move(schema), std::move(target)});
        page.choices->addItem(label, choice);
        return;
    }
    throw std::invalid_argument("Unknown settings variant page");
}

QString SettingsDialog::pageChoice(const QString& id) const
{
    for (const auto& page : _pages)
    {
        if (page.id == id && page.choices)
        {
            return page.choices->currentData().toString();
        }
    }
    return {};
}

void SettingsDialog::setPageChoice(const QString& id, const QString& choice)
{
    for (const auto& page : _pages)
    {
        if (page.id == id && page.choices)
        {
            const int index = page.choices->findData(choice);
            if (index >= 0)
            {
                page.choices->setCurrentIndex(index);
            }
        }
    }
}

void SettingsDialog::observe(PluginManager& manager, Project project, Bind bind)
{
    Q_ASSERT(!_manager);
    _manager             = &manager;
    _project             = std::move(project);
    _bind                = std::move(bind);
    const auto remaining = [this](const QString& owner) {
        auto registry = _manager->settingsRegistry();
        registry.removeOwner(owner);
        return _project(registry);
    };
    connect(
        &manager,
        &PluginManager::settingsRemovalRequested,
        this,
        [this, remaining](const QString& owner, QString& cause) {
            for (const auto& hidden : std::as_const(_inactive))
            {
                if (hidden.model && hidden.model->isDirty() && (hidden.owner == owner || hidden.provider == owner))
                {
                    cause = tr("Apply or discard the inactive connection draft before disabling %1.").arg(owner);
                    return;
                }
            }
            const auto                  candidate = remaining(owner);
            QSet<const SettingsSchema*> retained;
            for (const auto& category : candidate.categories)
            {
                for (const auto& page : category.pages)
                {
                    for (const auto& group : page.groups)
                    {
                        for (const auto& row : group.rows)
                        {
                            retained.insert(row.schema.get());
                        }
                    }
                }
            }
            for (const auto& page : _pages)
            {
                for (const auto& part : page.variants)
                {
                    if (!retained.contains(part.origin.get())
                        && (_pendingPersistence || (part.model && part.model->isDirty())))
                    {
                        cause = tr("Apply or discard changes on %1 before disabling %2.").arg(page.title, owner);
                        return;
                    }
                }
            }
        },
        Qt::DirectConnection);
    connect(
        &manager,
        &PluginManager::settingsRemoving,
        this,
        [this, remaining](const QString& owner) {
            _inactive.removeIf([&](auto it) {
                const auto& hidden = it.value();
                if (hidden.owner != owner && hidden.provider != owner)
                {
                    return false;
                }
                delete hidden.model;
                return true;
            });
            setTree(remaining(owner), _bind);
        },
        Qt::DirectConnection);
    connect(&manager, &PluginManager::settingsRemovalAborted, this, &SettingsDialog::refreshTree);
    connect(&manager, &PluginManager::pluginStarted, this, &SettingsDialog::refreshTree);
    refreshTree();
}

void SettingsDialog::switchTarget()
{
    const QScopedValueRollback guard(_switching, true);
    refreshTree();
}

void SettingsDialog::refreshTree()
{
    if (_manager)
    {
        setTree(_project(_manager->settingsRegistry()), _bind);
    }
}

void SettingsDialog::setTree(const SettingsRegistry::Tree& tree, const Bind& bind)
{
    const auto selected = currentPage();
    _scope              = tree.scope;
    if (!_buttons->button(QDialogButtonBox::RestoreDefaults))
    {
        auto* restore = _buttons->addButton(QDialogButtonBox::RestoreDefaults);
        restore->setText(tr("Restore defaults"));
        restore->setToolTip(tr("Restore defaults for the current page, including filtered settings."));
        connect(restore, &QPushButton::clicked, this, [this] {
            auto index = _pageIndex.value(currentPage(), -1);
            if (index < 0)
            {
                return;
            }
            for (const auto& part : _pages.at(index).variants)
            {
                if (part.model)
                {
                    part.model->restoreDefaults();
                }
            }
            _updateButtons();
        });
    }
    setWindowTitle(tree.title);
    {
        const QSignalBlocker                  selection(_tree->selectionModel());
        auto                                  previous = std::exchange(_pages, {});
        QHash<const SettingsSchema*, Variant> drafts;
        for (const auto& page : previous)
        {
            for (const auto& part : page.variants)
            {
                if (part.origin && part.model)
                {
                    drafts.insert(part.origin.get(), part);
                }
            }
        }

        _pageIndex.clear();
        _treeModel->clear();
        for (const auto& category : tree.categories)
        {
            for (const auto& page : category.pages)
            {
                QList<Variant>              parts;
                QSet<const SettingsSchema*> seen;
                for (const auto& group : page.groups)
                {
                    for (const auto& row : group.rows)
                    {
                        if (seen.contains(row.schema.get()))
                        {
                            continue;
                        }
                        seen.insert(row.schema.get());
                        Variant part {row.binding.node,
                                      SettingsSchema::forScope(row.schema, tree.scope),
                                      bind(row.binding)};
                        part.origin   = row.schema;
                        part.owner    = row.binding.owner;
                        part.provider = page.owner;
                        auto& cache   = drafts.contains(row.schema.get()) ? drafts : _inactive;
                        if (auto it = cache.find(row.schema.get()); it != cache.end())
                        {
                            part.model = it->model;
                            cache.erase(it);
                        }
                        if (!row.schema->page()->id.isEmpty())
                        {
                            parts.prepend(std::move(part));
                        }
                        else
                        {
                            parts.append(std::move(part));
                        }
                    }
                }
                _addPage(page.metadata.id,
                         category.metadata.title,
                         page.metadata.title,
                         {},
                         parts.first(),
                         &category,
                         &page);
                for (auto& old : previous)
                {
                    if (old.id != page.metadata.id
                        || !std::equal(old.variants.cbegin(),
                                       old.variants.cend(),
                                       parts.cbegin(),
                                       parts.cend(),
                                       [](const auto& a, const auto& b) { return a.origin == b.origin; }))
                    {
                        continue;
                    }
                    // Do not destroy the live selector while handling its valueChanged signal.
                    std::swap(old.widget, _pages.last().widget);
                    for (qsizetype i = 0; i < parts.size(); ++i)
                    {
                        parts[i].form = old.variants.at(i).form;
                    }
                    break;
                }
                _pages.last().variants = std::move(parts);
                _pages.last().layout   = page;
                _pages.last().item->setData(tree.searchText.value(page.metadata.id), SearchRole);
            }
        }
        for (const auto& page : previous)
        {
            delete page.widget;
        }
        for (auto it = drafts.begin(); it != drafts.end(); ++it)
        {
            it->form = nullptr;
            if (_switching)
            {
                _inactive.insert(it.key(), it.value());
            }
            else
            {
                delete it->model;
            }
        }
        _tree->expandAll();
        if (!selectPage(selected))
        {
            selectPage(tree.selectedPage);
        }
    }
    _filterPages();
}

void SettingsDialog::setVisible(bool visible)
{
    const bool initialize = visible && !_initialGeometrySet;
    if (initialize)
    {
        if (currentPage().isEmpty())
        {
            _filterPages();
        }
        _tree->expandAll();
        ensurePolished();
        layout()->activate();
        // Create the native window before measuring its title bar and resize borders.
        winId();
        _fitToScreen();
        _initialGeometrySet = true;
    }
    QDialog::setVisible(visible);
    if (initialize)
    {
        // Some platforms provide the complete frame margins only after showing.
        _fitToScreen();
    }
}

bool SettingsDialog::hasHeightForWidth() const
{
    // Wrapped page headings reflow inside the available space. The forms scroll,
    // so their preferred height must not become a native window height constraint.
    return false;
}

bool SettingsDialog::selectPage(const QString& id)
{
    const auto offset = _pageIndex.value(id, -1);
    if (offset < 0)
    {
        return false;
    }
    const auto index = _filter->mapFromSource(_pages.at(offset).item->index());
    if (!index.isValid())
    {
        return false;
    }
    _tree->setCurrentIndex(index);
    _tree->scrollTo(index);
    return true;
}

QString SettingsDialog::currentPage() const
{
    const auto index = _tree->currentIndex();
    return index.isValid() ? index.data(PageIdRole).toString() : QString {};
}

HelpSource::Topic SettingsDialog::helpContext() const
{
    HelpSource::Topic topic;
    topic.id       = "settings";
    topic.title    = tr("Settings");
    topic.markdown = tr("Select a settings page to view its parameter reference. Changes remain drafts until applied.");

    const auto* focused = focusWidget();
    for (const auto& page : _pages)
    {
        if (page.widget != _stack->currentWidget() || !page.active().form)
        {
            continue;
        }

        topic.id       = "settings." + page.id;
        topic.title    = page.title;
        topic.markdown = page.description;
        for (const auto& field : page.active().schema->fields())
        {
            const auto* editor = page.active().form->editor(field.key);
            if (!editor || !focused || (focused != editor && !editor->isAncestorOf(focused)))
            {
                continue;
            }

            const QString title  = field.title.isEmpty() ? field.key : field.title;
            topic.id            += '.' + field.key;
            topic.title         += " — " + title;
            topic.markdown       = "## " + title + "\n\n" + field.description + "\n\n" + topic.markdown;
            break;
        }
        topic.markdown += "\n\n" + HelpSource::schemaReference(*page.active().schema);
        break;
    }
    return topic;
}

SettingsFormModel* SettingsDialog::pageModel(const QString& id, const QString& node)
{
    const auto offset = _pageIndex.value(id, -1);
    if (offset < 0)
    {
        return nullptr;
    }
    auto& page = _pages[offset];
    if (node.isEmpty())
    {
        return _ensureModel(page, page.active());
    }
    for (auto& part : page.variants)
    {
        if (part.choice == node)
        {
            return _ensureModel(page, part);
        }
    }
    return nullptr;
}

void SettingsDialog::_checkPage(const QString&                               id,
                                const QString&                               category,
                                const QString&                               title,
                                const std::shared_ptr<const SettingsSchema>& schema) const
{
    if (id.trimmed().isEmpty() || category.trimmed().isEmpty() || title.trimmed().isEmpty() || !schema
        || _pageIndex.contains(id))
    {
        throw std::invalid_argument("Settings pages require a unique nonempty ID, category, title and schema");
    }
}

void SettingsDialog::_addPage(const QString&                    id,
                              const QString&                    category,
                              const QString&                    title,
                              const QString&                    description,
                              Variant                           variant,
                              const SettingsRegistry::Category* section,
                              const SettingsRegistry::Page*     navigation)
{
    _registry.checkWidget(variant.schema->widget());
    for (const auto& field : variant.schema->fields())
    {
        _registry.checkWidget(field.widget);
    }
    auto* widget  = new QWidget(_stack);
    auto* layout  = new QVBoxLayout(widget);
    auto* heading = new QLabel(title, widget);
    heading->setTextFormat(Qt::PlainText);
    auto font = heading->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() + 2);
    heading->setFont(font);
    layout->addWidget(heading);
    auto* detail = new QLabel(description, widget);
    detail->setTextFormat(Qt::PlainText);
    detail->setForegroundRole(QPalette::PlaceholderText);
    detail->setWordWrap(true);
    detail->setVisible(!description.isEmpty());
    layout->addWidget(detail);
    _stack->addWidget(widget);

    using IconRole            = SettingsWidgetRegistry::IconRole;
    const auto     categoryId = section ? section->metadata.id : category;
    QStandardItem* parent     = nullptr;
    for (int row = 0; row < _treeModel->rowCount(); ++row)
    {
        if (_treeModel->item(row)->data(CategoryIdRole).toString() == categoryId)
        {
            parent = _treeModel->item(row);
            break;
        }
    }
    if (!parent)
    {
        parent = new QStandardItem(section ? _registry.navigationIcon(section->owner,
                                                                      categoryId,
                                                                      section->metadata.icon,
                                                                      IconRole::Category) :
                                             Icons::icon(category == "Terminals" || category == "Terminal" ?
                                                             "square-terminal" :
                                                             "app-window"),
                                   category);
        parent->setData(categoryId, CategoryIdRole);
        parent->setData(category, SearchRole);
        _treeModel->appendRow(parent);
    }
    const auto pageIcon = id.endsWith("logging")                            ? "scan-text" :
                          id.endsWith("shortcuts")                          ? "keyboard" :
                          id.endsWith("appearance")                         ? "panels-top-left" :
                          id.endsWith("terminal") || id.endsWith("display") ? "text-cursor" :
                          id.endsWith("serial")                             ? "cable" :
                          id.endsWith("socket")                             ? "network" :
                          id.endsWith("console")                            ? "terminal" :
                          id.endsWith("suggestions")                        ? "pencil" :
                                                                              "plug";
    auto*      item     = new QStandardItem(navigation ? _registry.navigationIcon(navigation->owner,
                                                                                  id,
                                                                                  navigation->metadata.icon,
                                                                                  IconRole::Page) :
                                                         Icons::icon(pageIcon),
                                            title);
    item->setData(id, PageIdRole);
    _pageIndex.insert(id, _pages.size());
    _pages.append({id, category, title, description, item, widget, {std::move(variant)}});
    _indexPage(_pages.last());
    parent->appendRow(item);
    if (!navigation && isVisible())
    {
        _filterPages();
    }
}

void SettingsDialog::_indexPage(Page& page)
{
    const auto& variant = page.active();
    const auto& schema  = *variant.schema;
    QStringList search {page.category, page.title, page.description};
    QVariant    selection;
    if (const auto* field = schema.field(schema.discriminator()))
    {
        selection = variant.model ? variant.model->value(field->key) :
                                    std::visit(
                                        [&](const auto& target) {
                                            return target.isValid() ?
                                                       target.value(field->settingsPath, field->defaultValue) :
                                                       QVariant {};
                                        },
                                        variant.target);
    }
    for (const auto& field : schema.fields())
    {
        if (field.variants.isEmpty()
            || (selection.typeId() == QMetaType::QString && field.variants.contains(selection.toString())))
        {
            search.append(field.searchText);
        }
    }
    const QSignalBlocker blocker(_tree->selectionModel());
    page.item->setData(search.join('\n'), SearchRole);
}

SettingsFormModel* SettingsDialog::_ensureModel(Page& page, Variant& variant)
{
    if (variant.model)
    {
        return variant.model;
    }
    auto* model = std::visit(
        [&](const auto& target) {
            return target.isValid() ? new SettingsFormModel(variant.schema, target, this) : nullptr;
        },
        variant.target);
    if (!model)
    {
        _error->setText(tr("The settings target is no longer available."));
        return nullptr;
    }
    variant.model            = model;
    const auto discriminator = variant.schema->discriminator();
    if (!discriminator.isEmpty())
    {
        connect(model,
                &SettingsFormModel::fieldChanged,
                this,
                [this, model, discriminator, id = page.id](const QString& key) {
                    auto& current = _pages[_pageIndex.value(id)];
                    if (key == discriminator && current.active().model == model)
                    {
                        _indexPage(current);
                        _filterPages();
                    }
                });
    }
    connect(model, &SettingsFormModel::dirtyChanged, this, &SettingsDialog::_updateButtons);
    return model;
}

bool SettingsDialog::_materialize(Page& page)
{
    auto& variant = page.active();
    if (variant.form)
    {
        return true;
    }
    try
    {
        for (auto& part : page.variants)
        {
            if (!page.composed() && &part != &variant)
            {
                continue;
            }
            auto* model = _ensureModel(page, part);
            if (!model)
            {
                throw std::runtime_error("Settings scope has expired");
            }
            QString owner;
            for (const auto& group : page.layout.groups)
            {
                for (const auto& row : group.rows)
                {
                    if (row.binding.node == part.choice)
                    {
                        owner = row.binding.owner;
                        break;
                    }
                }
            }
            part.form = new SettingsFormWidget(*model,
                                               _registry,
                                               variant.form ? static_cast<QWidget*>(variant.form) : page.widget,
                                               page.composed() ? &page.layout : nullptr,
                                               owner,
                                               variant.form,
                                               _scope);
        }
    }
    catch (const std::exception& error)
    {
        delete variant.form;
        for (auto& part : page.variants)
        {
            if (page.composed() || &part == &variant)
            {
                part.form = nullptr;
            }
        }
        _error->setText(QString::fromUtf8(error.what()));
        return false;
    }
    static_cast<QVBoxLayout*>(page.widget->layout())->addWidget(variant.form, 1);
    return true;
}

void SettingsDialog::_fitToScreen()
{
    if (const auto* currentScreen = screen())
    {
        const auto  available = currentScreen->availableGeometry();
        const auto  borders   = windowHandle()->frameMargins();
        const QSize decorations(borders.left() + borders.right(), borders.top() + borders.bottom());
        resize(QSize(1100, 760).boundedTo(available.size() - decorations));
        const QSize frameSize = size() + decorations;
        move(available.topLeft()
             + QPoint((available.width() - frameSize.width()) / 2, (available.height() - frameSize.height()) / 2));
    }
}

void SettingsDialog::_filterPages()
{
    const QString selected = currentPage();
    const QString query    = _search->text().trimmed();
    {
        // The proxy can temporarily select a different row while it removes matches.
        const QSignalBlocker blocker(_tree->selectionModel());
        _filter->setFilterFixedString(query);
        if (!query.isEmpty())
        {
            _tree->expandAll();
        }
        if (selected.isEmpty() || !selectPage(selected))
        {
            const auto first = _filter->index(0, 0);
            _tree->setCurrentIndex(first.isValid() ? _filter->index(0, 0, first) : QModelIndex {});
        }
    }
    _showSelection();
}

void SettingsDialog::_showSelection()
{
    auto index = _tree->currentIndex();
    if (index.isValid() && index.data(PageIdRole).toString().isEmpty() && _filter->rowCount(index) > 0)
    {
        _tree->setCurrentIndex(_filter->index(0, 0, index));
        return;
    }
    const QString id     = currentPage();
    const auto    offset = _pageIndex.value(id, -1);
    if (offset >= 0)
    {
        auto&         page      = _pages[offset];
        const QString query     = _search->text().trimmed();
        const bool    wholePage = page.category.contains(query, Qt::CaseInsensitive)
                               || page.title.contains(query, Qt::CaseInsensitive)
                               || page.description.contains(query, Qt::CaseInsensitive);
        if (!_materialize(page))
        {
            _stack->setCurrentWidget(_empty);
            _updateButtons();
            return;
        }
        for (auto& part : page.variants)
        {
            if (part.form && (page.composed() || &part == &page.active()))
            {
                part.form->setFilter(wholePage ? QString {} : query);
            }
        }
        page.active().form->show();
        _stack->setCurrentWidget(page.widget);
    }
    else
    {
        _stack->setCurrentWidget(_empty);
    }
    _updateButtons();
}

bool SettingsDialog::Page::dirty() const
{
    if (choices && choices->currentData().toString() != originalChoice)
    {
        return true;
    }
    for (const auto& part : variants)
    {
        if ((composed() || &part == &active()) && part.model && part.model->isDirty())
        {
            return true;
        }
    }
    return false;
}

bool SettingsDialog::_apply()
{
    QList<Page*> targets;
    for (auto it = _pages.rbegin(); it != _pages.rend(); ++it)
    {
        if (it->dirty())
        {
            targets.append(&*it);
        }
    }
    if (targets.isEmpty() && !_pendingPersistence && _pageIndex.contains(currentPage()))
    {
        targets.append(&_pages[_pageIndex.value(currentPage())]);
    }

    QString         error;
    QList<Variant*> writes;
    for (auto* page : targets)
    {
        if (!_materialize(*page))
        {
            return false;
        }
        for (auto& part : page->variants)
        {
            if (!page->composed() && &part != &page->active())
            {
                continue;
            }
            if (page->composed() && !part.model->isDirty())
            {
                continue;
            }
            if (!part.model->isValid() || !part.model->canApply(&error))
            {
                _search->clear();
                selectPage(page->id);
                part.form->focusFirstError();
                const auto errors = part.model->errors();
                _error->setText(!errors.isEmpty() ? errors.first().message :
                                error.isEmpty()   ? tr("Correct invalid settings before applying.") :
                                                    error);
                _updateButtons();
                return false;
            }
            writes.append(&part);
        }
    }

    for (auto* part : writes)
    {
        if (!part->model->apply(&error))
        {
            _error->setText(error);
            _updateButtons();
            return false;
        }
        _pendingPersistence = true;
    }
    if (_pendingPersistence && _persist && !_persist(&error))
    {
        _pendingPersistence = true;
        _error->setText(error);
        _updateButtons();
        return false;
    }
    _pendingPersistence = false;
    for (auto& page : _pages)
    {
        if (page.choices)
        {
            page.originalChoice = page.choices->currentData().toString();
        }
    }
    refreshInheritedValues();
    _error->clear();
    _updateButtons();
    emit applied();
    return true;
}

void SettingsDialog::_updateButtons()
{
    bool dirty = false;
    for (const auto& page : _pages)
    {
        dirty = dirty || page.dirty();
    }
    if (auto* restore = _buttons->button(QDialogButtonBox::RestoreDefaults))
    {
        restore->setEnabled(!currentPage().isEmpty());
    }
    _buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
    _buttons->button(QDialogButtonBox::Apply)->setEnabled(dirty || _pendingPersistence);
}

void SettingsDialog::refreshInheritedValues()
{
    if (_pendingPersistence)
    {
        return;
    }
    for (auto& page : _pages)
    {
        for (auto& variant : page.variants)
        {
            if (variant.model)
            {
                variant.model->refreshIfChanged();
            }
        }
        if (!page.active().model && !page.active().schema->discriminator().isEmpty())
        {
            _indexPage(page);
        }
    }
    if (!_search->text().trimmed().isEmpty())
    {
        _filterPages();
    }
}
