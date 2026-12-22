#include <QCheckBox>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QPaintEvent>
#include <QPainter>
#include <QPixmapCache>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStyleOptionGroupBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <algorithm>

namespace
{
// Native QScrollArea frames can fill the viewport with Base. Keep the form's
// Window brush without making the content another opaque repaint boundary.
class FormContents final : public QWidget
{
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPainter painter(this);
        painter.fillRect(event->rect(), palette().brush(backgroundRole()));
    }
};

// The Windows 11 style redraws the entire rounded frame for each group on
// every visit. Cache only the native frame and title, never any field pixels.
class FormGroup final : public QGroupBox
{
public:
    using QGroupBox::QGroupBox;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        const qreal scale      = devicePixelRatioF();
        const auto  background = parentWidget()->palette().window();
        // Keep fractional pixel alignment with Qt and limit a single entry to 1 MiB.
        if (style()->objectName() != "windows11" || scale != qRound(scale)
            || scale * width() * scale * height() > 256 * 1024 || isCheckable() || isFlat()
            || alignment() != Qt::AlignLeft || background.style() != Qt::SolidPattern || !background.isOpaque()
            || title().contains('&'))
        {
            QGroupBox::paintEvent(event);
            return;
        }
        QStyleOptionGroupBox option;
        initStyleOption(&option);
        const auto key = QStringLiteral("Termaster.SettingsGroup.%1.%2.%3.%4.%5.%6.%7.%8.%9.%10")
                             .arg(width())
                             .arg(height())
                             .arg(scale)
                             .arg(logicalDpiY())
                             .arg(background.color().rgba())
                             .arg(palette().cacheKey())
                             .arg(int(option.state))
                             .arg(int(option.direction))
                             .arg(font().key(), title());
        QPixmap    frame;
        if (!QPixmapCache::find(key, &frame))
        {
            frame = QPixmap(size() * scale);
            if (frame.isNull())
            {
                QGroupBox::paintEvent(event);
                return;
            }
            frame.setDevicePixelRatio(scale);
            frame.fill(background.color());
            QPainter painter(&frame);
            painter.setFont(font());
            style()->drawComplexControl(QStyle::CC_GroupBox, &option, &painter, this);
            painter.end();
            QPixmapCache::insert(key, frame);
        }
        QPainter(this).drawPixmap(0, 0, frame);
    }
};

void sizeReset(QToolButton* reset, const QWidget* control, int height = -1)
{
    reset->setFixedHeight(SettingsFieldEditor::controlVisualHeight(control, height));
    const int iconHeight = std::clamp(reset->height() - 4, 1, 14);
    reset->setIconSize(QSize(iconHeight, iconHeight));
}
} // namespace

SettingsFormWidget::SettingsFormWidget(SettingsFormModel&            model,
                                       SettingsWidgetRegistry&       registry,
                                       QWidget*                      parent,
                                       const SettingsRegistry::Page* page,
                                       const QString&                owner,
                                       SettingsFormWidget*           shared,
                                       SettingsLayout::Scope         scope) :
    QWidget(parent), _registry(registry), _composed(page != nullptr),
    _customBody(registry.isPageBody(model.schema().widget())), _scope(scope), _model(&model)
{
    if (shared)
    {
        hide();
        _body   = shared->_body;
        _groups = shared->_groups;
    }
    else
    {
        auto* outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        auto* scroll = new QScrollArea(this);
        scroll->setWidgetResizable(true);
        auto* contents = new FormContents(scroll->viewport());
        _body          = new QVBoxLayout(contents);
        scroll->setWidget(contents);
        scroll->viewport()->setAutoFillBackground(false);
        contents->setAutoFillBackground(false);
        outer->addWidget(scroll);
    }
    auto* contents = _body->parentWidget();
    auto  addGroup = [&](const QString& id, const QString& title) {
        if (_groups.contains(id))
        {
            return;
        }
        auto* box  = new FormGroup(title, contents);
        auto* form = new QFormLayout(box);
        form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
        form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
        form->setRowWrapPolicy(QFormLayout::DontWrapRows);
        _groups.insert(id, {title, box, form});
        _body->addWidget(box);
    };
    if (page)
    {
        for (const auto& group : page->groups)
        {
            addGroup(group.metadata.id, group.metadata.title);
            int position = 0;
            for (const auto& row : group.rows)
            {
                if (row.binding.owner == owner)
                {
                    _positions.insert(row.key, position);
                }
                ++position;
            }
        }
    }
    else
    {
        for (const auto& group : model.schema().groups())
        {
            addGroup(group.id, group.title);
        }
    }
    for (const auto& field : model.schema().fields())
    {
        addGroup(field.group, field.group.isEmpty() ? tr("Settings") : field.group);
        if (!_customBody)
        {
            registry.checkWidget(field.widget);
        }
    }
    if (!shared && !_customBody)
    {
        _body->addStretch();
    }
    if (_customBody)
    {
        QStringList keys;
        for (const auto& field : model.schema().fields())
        {
            keys.append(field.key);
        }
        _auxiliary = registry.createBody(model, keys, contents);
        _body->insertWidget(0, _auxiliary);
    }
    else
    {
        _ensureActiveRows();
        if (!model.schema().widget().isEmpty())
        {
            SettingsSchema::Field presentation;
            presentation.widget       = model.schema().widget();
            presentation.presentation = model.schema().presentation();
            _auxiliary                = registry.create(presentation, contents);
            _body->insertWidget(0, _auxiliary);
            _refreshContext();
        }
    }
    _applyFilter();
    connect(&model, &SettingsFormModel::fieldChanged, this, &SettingsFormWidget::_refresh);
    connect(&model, &SettingsFormModel::validationChanged, this, &SettingsFormWidget::_refreshErrors);
    connect(&model, &QObject::destroyed, this, [this] { setEnabled(false); });
    _refreshErrors();
}

void SettingsFormWidget::_ensureActiveRows()
{
    const QScopedValueRollback building(_building, true);
    const QScopedValueRollback updating(_updating, false);
    const auto&                schema = _model->schema();
    _selection                        = _model->value(schema.discriminator());
    QHash<QString, int> positions;
    for (const auto& field : schema.fields())
    {
        auto& row = positions[field.group];
        if (!_rows.contains(field.key) && _model->isActive(field.key))
        {
            _addField(field, row);
        }
        if (_rows.contains(field.key))
        {
            ++row;
        }
    }
}

void SettingsFormWidget::_addField(const SettingsSchema::Field& field, int row)
{
    const auto& group     = _groups[field.group];
    auto*       container = new QWidget(group.box);
    if (_composed)
    {
        const auto position = _positions.value(field.key, field.order);
        container->setProperty("settingsPosition", position);
        row = 0;
        while (row < group.form->rowCount())
        {
            auto* item = group.form->itemAt(row, QFormLayout::FieldRole);
            if (!item)
            {
                item = group.form->itemAt(row, QFormLayout::SpanningRole);
            }
            if (item && item->widget()->property("settingsPosition").toInt() > position)
            {
                break;
            }
            ++row;
        }
    }
    auto* fieldLayout = new QVBoxLayout(container);
    fieldLayout->setContentsMargins(0, 0, 0, 0);
    auto* controlRow = new QHBoxLayout;
    controlRow->setContentsMargins(0, 0, 0, 0);
    controlRow->setSpacing(6);
    fieldLayout->addLayout(controlRow);
    auto* editorWidget = _registry.create(field, container);
    _editors.insert(field.key, editorWidget);
    editorWidget->setToolTip(field.description);
    if (!_model->supportsInheritance() && !field.required)
    {
        auto* present = new QCheckBox(tr("Set value"), container);
        present->setToolTip(
            tr("Uncheck to remove the value from the active scope. An inherited value becomes active again."));
        present->setEnabled(!field.readOnly);
        _presence.insert(field.key, present);
        controlRow->addWidget(present, 0, Qt::AlignVCenter);
        connect(present, &QCheckBox::toggled, this, [this, key = field.key](bool checked) {
            if (!_model || _updating)
            {
                return;
            }
            if (checked)
            {
                _model->setValue(key,
                                 _model->supportsInheritance() ? _model->value(key) : _editors.value(key)->value());
            }
            else
            {
                _model->removeValue(key);
            }
        });
    }
    const bool compact = editorWidget->sizePolicy().horizontalPolicy() == QSizePolicy::Maximum;
    controlRow->addWidget(editorWidget, compact ? 0 : 1);
    if (compact && _composed)
    {
        controlRow->addStretch();
    }
    if (_model->supportsInheritance())
    {
        if (_composed)
        {
            auto* source = new QLabel(container);
            source->setObjectName("source_" + field.key);
            source->setMinimumWidth(source->fontMetrics().horizontalAdvance(tr("Application")) + 4);
            _sources.insert(field.key, source);
            controlRow->addWidget(source);
        }
        // Reserve the override action without polishing a hidden tool button.
        controlRow->addSpacing(_resetWidth + controlRow->spacing());
    }
    if (compact && !_composed)
    {
        controlRow->addStretch();
    }
    const auto title = field.title.isEmpty() ? field.key : field.title;
    if (field.presentation.value("fullWidth").toBool())
    {
        editorWidget->setAccessibleName(title);
        group.form->insertRow(row, container);
    }
    else
    {
        auto* label = new QLabel(title, group.box);
        label->setTextFormat(Qt::PlainText);
        auto* control = editorWidget->primaryControl();
        if (control->accessibleName().isEmpty())
        {
            control->setAccessibleName(title);
        }
        label->setBuddy(control);
        label->setToolTip(field.description);
        group.form->insertRow(row, label, container);
    }
    _rows.insert(field.key, {field, container, controlRow, true});
    connect(editorWidget, &SettingsFieldEditor::valueChanged, this, [this, key = field.key, editorWidget] {
        if (!_model || _updating)
        {
            return;
        }
        _updating = true;
        if (editorWidget->hasAcceptableInput())
        {
            _model->setValue(key, editorWidget->value());
        }
        _model->setInputError(key, editorWidget->inputError());
        _updating = false;
        _refreshState(key);
        _refreshContext();
    });
    connect(editorWidget, &SettingsFieldEditor::validationChanged, this, [this, key = field.key, editorWidget] {
        if (!_model || _updating)
        {
            return;
        }
        _model->setInputError(key, editorWidget->inputError());
    });
    _refresh(field.key);
}

void SettingsFormWidget::setFilter(const QString& text)
{
    const auto query = text.trimmed();
    if (_filter.compare(query, Qt::CaseInsensitive) == 0)
    {
        return;
    }
    _filter = query;
    _applyFilter();
}

bool SettingsFormWidget::hasMatches() const
{
    return _hasMatches;
}

QStringList SettingsFormWidget::visibleFields() const
{
    QStringList keys;
    for (auto it = _rows.cbegin(); it != _rows.cend(); ++it)
    {
        if (it->visible)
        {
            keys.append(it.key());
        }
    }
    keys.sort();
    return keys;
}

bool SettingsFormWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Resize || event->type() == QEvent::Show || event->type() == QEvent::StyleChange
        || event->type() == QEvent::FontChange)
    {
        if (auto* reset = _resetControls.value(watched))
        {
            const auto* control = qobject_cast<QWidget*>(watched);
            sizeReset(reset, control);
        }
    }
    return QWidget::eventFilter(watched, event);
}

void SettingsFormWidget::_applyFilter()
{
    if (!_model)
    {
        return;
    }
    QList<QFormLayout*> changedLayouts;
    QSet<QString>       visibleGroups;
    _hasMatches = _customBody;
    for (const auto& field : _model->schema().fields())
    {
        auto it = _rows.find(field.key);
        if (it == _rows.end())
        {
            continue;
        }
        const auto& group   = _groups[field.group];
        const bool  visible = _model->isActive(field.key)
                           && (_filter.isEmpty() || field.searchText.contains(_filter, Qt::CaseInsensitive)
                               || ((_composed || field.group.isEmpty())
                                   && group.title.contains(_filter, Qt::CaseInsensitive)));
        if (visible != it->visible)
        {
            // Showing a child can synchronously activate its parent layout. Batch row changes.
            if (group.form->isEnabled())
            {
                group.form->setEnabled(false);
                changedLayouts.append(group.form);
            }
            it->visible = visible;
            group.form->setRowVisible(it->container, it->visible);
        }
        if (it->visible)
        {
            visibleGroups.insert(field.group);
            _hasMatches = true;
        }
    }
    for (auto* form : std::as_const(changedLayouts))
    {
        form->setEnabled(true);
        form->invalidate();
    }
    for (auto it = _groups.cbegin(); it != _groups.cend(); ++it)
    {
        bool visible = visibleGroups.contains(it.key());
        if (_composed && !visible)
        {
            for (int i = 0; i < it->form->rowCount(); ++i)
            {
                if (it->form->isRowVisible(i))
                {
                    visible = true;
                    break;
                }
            }
        }
        if (it->box->isHidden() == visible)
        {
            it->box->setVisible(visible);
        }
    }
    if (!_composed && !_hasMatches && !_empty)
    {
        _empty = new QLabel(tr("No settings match your search."), _body->parentWidget());
        _empty->setTextFormat(Qt::PlainText);
        _empty->setWordWrap(true);
        _body->insertWidget(_body->count() - 1, _empty);
    }
    if (_empty)
    {
        _empty->setVisible(!_hasMatches);
    }
    if (_auxiliary)
    {
        _auxiliary->setVisible(_hasMatches);
    }
}

SettingsFieldEditor* SettingsFormWidget::editor(const QString& key) const
{
    return _editors.value(key);
}

void SettingsFormWidget::_refresh(const QString& key)
{
    if (!_model || _updating)
    {
        return;
    }
    auto* fieldEditor = _editors.value(key);
    if (!fieldEditor)
    {
        return;
    }
    const auto* it = _model->schema().field(key);
    _updating      = true;
    fieldEditor->setValue(_model->value(key));
    fieldEditor->setEnabled(!it->readOnly && (_model->supportsInheritance() || _model->contains(key) || it->required));
    if (auto* presence = _presence.value(key))
    {
        const QSignalBlocker blocker(presence);
        presence->setChecked(_model->supportsInheritance() ? _model->hasOverride(key) : _model->contains(key));
    }
    _updating = false;
    // Loaded and programmatic values must satisfy custom editor semantics too.
    _model->setInputError(key, fieldEditor->inputError());
    _refreshState(key);
    _refreshContext();
}

QToolButton* SettingsFormWidget::_createReset(const Row& row, SettingsFieldEditor* editorWidget)
{
    const auto& field = row.field;
    auto*       reset = new QToolButton(row.container);
    reset->setObjectName(QStringLiteral("reset_") + field.key);
    if (_resetIcon.isNull())
    {
        _resetIcon = Icons::icon("undo-2", _composed ? palette().color(QPalette::Link) : QColor("#33200c"));
    }
    reset->setIcon(_resetIcon);
    reset->setFocusPolicy(Qt::TabFocus);
    reset->setAccessibleName(tr("Reset %1 to inherited value").arg(field.title.isEmpty() ? field.key : field.title));
    auto*     control = editorWidget->primaryControl();
    const int height  = control->isVisible() ? control->height() : control->sizeHint().height();
    reset->setFixedWidth(_resetWidth);
    sizeReset(reset, control, height);
    _resetControls.insert(control, reset);
    control->installEventFilter(this);
    if (_composed)
    {
        reset->setAutoRaise(true);
    }
    else
    {
        reset->setStyleSheet("QToolButton { background: #f0a13b; border: 1px solid #b87522; border-radius: 4px; }"
                             "QToolButton:hover { background: #ffbd66; }"
                             "QToolButton:pressed { background: #d98a24; }"
                             "QToolButton:disabled { background: #d8c6ad; border-color: #b8aa98; }");
    }
    auto resetPolicy = reset->sizePolicy();
    resetPolicy.setRetainSizeWhenHidden(true);
    reset->setSizePolicy(resetPolicy);
    _resets.insert(field.key, reset);
    auto*     controls = row.controls;
    const int slot     = _composed ? controls->count() - 1 : 1;
    delete controls->takeAt(slot);
    controls->insertWidget(slot, reset, 0, Qt::AlignVCenter);
    // A late action belongs after all controls of the editor, including compound editors.
    QWidget* last = nullptr;
    for (auto* child = editorWidget->nextInFocusChain(); child != editorWidget && editorWidget->isAncestorOf(child);
         child       = child->nextInFocusChain())
    {
        if (child->focusPolicy() & Qt::TabFocus)
        {
            last = child;
        }
    }
    if (last)
    {
        QWidget::setTabOrder(last, reset);
    }
    connect(reset, &QToolButton::clicked, this, [this, key = field.key] {
        if (_model)
        {
            _model->removeValue(key);
        }
    });
    return reset;
}

void SettingsFormWidget::_refreshState(const QString& key)
{
    if (!_model || !_model->supportsInheritance())
    {
        return;
    }
    auto* editor = _editors.value(key);
    if (!editor)
    {
        return;
    }
    const bool inherited = !_model->hasOverride(key);
    if (auto* source = _sources.value(key))
    {
        const auto hops  = inherited ? _model->inheritedDistance(key) : 0;
        const auto level = hops < 0 || hops > 3 ? 0 : static_cast<int>(_scope) >> hops;
        switch (static_cast<SettingsLayout::Scope>(level))
        {
            case SettingsLayout::Scope::Application:
                source->setText(tr("Application"));
                break;
            case SettingsLayout::Scope::Workspace:
                source->setText(tr("Workspace"));
                break;
            case SettingsLayout::Scope::Session:
                source->setText(tr("Session"));
                break;
            case SettingsLayout::Scope::Terminal:
                source->setText(tr("Terminal"));
                break;
            default:
                source->setText(tr("Default"));
                break;
        }
        source->setForegroundRole(inherited ? QPalette::PlaceholderText : QPalette::Link);
    }
    editor->setProperty("settingsInherited", inherited);
    const auto fallback = _model->inheritedValue(key);
    QString    shown    = fallback.isValid() ? fallback.toString() : tr("No value");
    if (fallback.typeId() == QMetaType::QVariantMap || fallback.typeId() == QMetaType::QVariantList)
    {
        shown = QString::fromUtf8(QJsonDocument::fromVariant(fallback).toJson(QJsonDocument::Compact));
    }
    const auto row   = _rows.constFind(key);
    auto*      reset = _resets.value(key);
    if (!reset && !inherited)
    {
        reset = _createReset(*row, editor);
    }
    if (reset)
    {
        reset->setToolTip(tr("Remove only this local override on Apply. Inherited or default value: %1").arg(shown));
        reset->setAccessibleDescription(reset->toolTip());
        reset->setVisible(!inherited);
        reset->setEnabled(_model->canReset(key));
    }
    const auto&   field = row->field;
    const QString state = inherited ? tr("Inherited value: %1. Edit to override.").arg(shown) :
                                      tr("Local override. Reset value: %1").arg(shown);
    editor->setToolTip(field.description.isEmpty() ? state : field.description + "\n" + state);
    editor->setAccessibleDescription(state);
}

void SettingsFormWidget::_refreshErrors()
{
    if (!_model)
    {
        return;
    }
    if (_building)
    {
        return;
    }
    const auto key = _model->schema().discriminator();
    if (!_customBody && !key.isEmpty())
    {
        const auto selection = _model->value(key);
        if (_selection.typeId() != selection.typeId() || _selection != selection)
        {
            _ensureActiveRows();
            _applyFilter();
        }
    }

    QHash<QLabel*, QString> messages;
    for (const auto& error : _model->errors())
    {
        QString field = error.path;
        if (!_rows.contains(field) && field.startsWith('/'))
        {
            field = field.section('/', 1, 1);
            field.replace("~1", "/");
            field.replace("~0", "~");
        }
        const auto row     = _rows.constFind(field);
        const bool summary = row == _rows.cend();
        auto&      label   = summary ? _summary : _errors[field];
        if (!label)
        {
            label = new QLabel(summary ? _body->parentWidget() : row->container);
            label->setTextFormat(Qt::PlainText);
            label->setWordWrap(true);
            label->setStyleSheet("color: #c43c35;");
            label->setAccessibleName(summary ? tr("Form validation errors") : tr("Validation error"));
            if (summary)
            {
                _body->insertWidget(0, label);
            }
            else
            {
                row->container->layout()->addWidget(label);
            }
        }
        auto& message = messages[label];
        if (!message.isEmpty())
        {
            message += '\n';
        }
        message += error.message;
    }
    const auto update = [&](QLabel* label) {
        const auto text = messages.value(label);
        if (label->text() != text)
        {
            label->setText(text);
            label->setVisible(!text.isEmpty());
        }
    };
    if (_summary)
    {
        update(_summary);
    }
    for (auto* label : std::as_const(_errors))
    {
        update(label);
    }
}

void SettingsFormWidget::focusFirstError()
{
    if (!_model)
    {
        return;
    }
    for (const auto& field : _model->schema().fields())
    {
        auto* error = _errors.value(field.key);
        if (error && !error->text().isEmpty() && _model->isActive(field.key))
        {
            auto* control = _editors.value(field.key)->primaryControl();
            control->setFocus(Qt::OtherFocusReason);
            for (auto* view = control->parentWidget(); view; view = view->parentWidget())
            {
                if (auto* scroll = qobject_cast<QScrollArea*>(view))
                {
                    scroll->ensureWidgetVisible(control);
                    break;
                }
            }
            return;
        }
    }
}

void SettingsFormWidget::_refreshContext()
{
    if (!_auxiliary || !_model || _building)
    {
        return;
    }
    QVariantMap context;
    for (const auto& field : _model->schema().fields())
    {
        if (_model->isActive(field.key))
        {
            context.insert(field.settingsPath, _model->value(field.key));
        }
    }
    if (_context != context)
    {
        _context = context;
        _auxiliary->setContext(context);
    }
}
