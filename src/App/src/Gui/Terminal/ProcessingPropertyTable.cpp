#include "ProcessingPropertyTable.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QToolButton>
#include <algorithm>
#include <stdexcept>

namespace
{
// The Windows style otherwise substitutes its own text color on auto-raised buttons.
void styleSection(QToolButton& button, const QPalette& colors)
{
    button.setStyleSheet(QString("QToolButton { color: %1; background: transparent; border: none; padding: 2px; } "
                                 "QToolButton:hover { background: %2; color: %3; }")
                             .arg(colors.color(QPalette::ButtonText).name(),
                                  colors.color(QPalette::Highlight).name(),
                                  colors.color(QPalette::HighlightedText).name()));
}
} // namespace

ProcessingPropertyTable::ProcessingPropertyTable(QWidget* parent) : QTableWidget(parent)
{
    setColumnCount(2);
    setHorizontalHeaderLabels({tr("Parameter"), tr("Value")});
    horizontalHeader()->hide();
    setShowGrid(false);
    setFrameShape(QFrame::NoFrame);
    horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    verticalHeader()->hide();
    setSelectionMode(QAbstractItemView::NoSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSortingEnabled(false);
}

ProcessingPropertyTable::~ProcessingPropertyTable()
{
    clearRows();
}

void ProcessingPropertyTable::changeEvent(QEvent* event)
{
    QTableWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange)
    {
        for (const auto& entry : _entries)
        {
            if (entry.button)
            {
                styleSection(*entry.button, palette());
            }
        }
    }
}

int ProcessingPropertyTable::addSection(int            parent,
                                        const QString& stableKey,
                                        const QString& title,
                                        bool           collapsible,
                                        bool           expanded)
{
    _checkBuilding();
    _checkParent(parent);
    for (const auto& existing : _entries)
    {
        if (existing.section && existing.key == stableKey)
        {
            throw std::invalid_argument("Duplicate property section key");
        }
    }

    Entry entry;
    entry.parent   = parent;
    entry.section  = true;
    entry.expanded = !collapsible || expanded;
    entry.key      = stableKey;
    entry.title    = title;
    entry.caption  = parent == NoSection ? title : _entries[parent].caption + QStringLiteral(" / ") + title;

    int depth = 0;
    for (int ancestor = parent; ancestor != NoSection; ancestor = _entries[ancestor].parent)
    {
        ++depth;
    }
    if (!collapsible)
    {
        auto* label = new QLabel(title, this);
        label->setTextFormat(Qt::PlainText);
        label->setAccessibleName(entry.caption);
        label->setToolTip(entry.caption);
        label->setContentsMargins(12, 3, 6, 3);
        label->setBackgroundRole(QPalette::AlternateBase);
        label->setForegroundRole(QPalette::Text);
        label->setAutoFillBackground(true);
        auto font = label->font();
        font.setWeight(QFont::DemiBold);
        label->setFont(font);
        entry.widgets[0] = label;
    }
    else
    {
        auto* cell = new QWidget(this);
        cell->setBackgroundRole(QPalette::Button);
        cell->setAutoFillBackground(true);
        auto* layout = new QHBoxLayout(cell);
        layout->setContentsMargins(5 + std::min(depth, 5) * 10, 3, 6, 3);
        auto* button = new QToolButton(cell);
        button->setAutoRaise(true);
        styleSection(*button, palette());
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        button->setText(title);
        button->setToolTip(entry.caption);
        auto font = button->font();
        font.setBold(!depth);
        button->setFont(font);
        layout->addWidget(button, 0, Qt::AlignLeft);
        layout->addStretch();
        entry.widgets[0] = cell;
        entry.button     = button;
    }

    const int id = _entries.size();
    _entries.push_back(std::move(entry));
    if (parent == NoSection)
    {
        _roots.push_back(id);
    }
    else
    {
        _entries[parent].children.push_back(id);
    }
    if (auto* toggle = _entries[id].button.data())
    {
        connect(toggle, &QToolButton::clicked, this, [this, id] {
            auto& section    = _entry(id);
            section.expanded = !section.expanded;
            _refreshSections();
            _refreshVisibility();
        });
    }
    _refreshSections();
    return id;
}

int ProcessingPropertyTable::addField(int parent, const QString& title, const QString& description)
{
    _checkBuilding();
    _checkParent(parent);

    Entry entry;
    entry.parent      = parent;
    entry.title       = title;
    entry.description = description;
    const int id      = _entries.size();
    _entries.push_back(std::move(entry));
    if (parent == NoSection)
    {
        _roots.push_back(id);
    }
    else
    {
        _entries[parent].children.push_back(id);
    }
    return id;
}

void ProcessingPropertyTable::setRowWidget(int entry, int column, QWidget* widget)
{
    _checkBuilding();
    auto& target = _entry(entry);
    if (column < 0 || column >= 2 || target.section || !widget || target.widgets[column])
    {
        throw std::invalid_argument("Invalid property row widget");
    }
    widget->setParent(this);
    widget->hide();
    target.widgets[column] = widget;
}

void ProcessingPropertyTable::setFieldActive(int entry, bool active)
{
    auto& target = _entry(entry);
    if (target.section)
    {
        throw std::invalid_argument("A property section is not a field");
    }
    target.active = active;
    _refreshVisibility();
}

void ProcessingPropertyTable::populate()
{
    _checkBuilding();
    for (const int root : _roots)
    {
        _appendOrder(root);
    }
    setRowCount(_order.size());
    for (int row = 0; row < _order.size(); ++row)
    {
        auto& entry = _entries[_order[row]];
        entry.row   = row;
        auto* label = new QTableWidgetItem(entry.section ? QString {} : entry.title);
        label->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        label->setToolTip(entry.description);
        setItem(row, 0, label);
        const bool fullWidth = entry.section || (entry.title.isEmpty() && entry.widgets[0] && !entry.widgets[1]);
        if (fullWidth)
        {
            setSpan(row, 0, 1, 2);
        }
        if (entry.section)
        {
            label->setData(Qt::AccessibleTextRole, entry.caption);
            label->setData(Qt::UserRole, entry.key);
        }

        int height = fontMetrics().height() + 4;
        for (int column = 0; column < 2; ++column)
        {
            auto* widget = entry.widgets[column].data();
            if (!widget)
            {
                continue;
            }
            widget->ensurePolished();
            for (auto* child : widget->findChildren<QWidget*>())
            {
                child->ensurePolished();
            }
            if (widget->layout())
            {
                widget->layout()->activate();
            }
            const auto preferred = widget->sizeHint().expandedTo(widget->minimumSizeHint());
            height               = std::max(height, preferred.height());
            if (!item(row, column))
            {
                setItem(row, column, new QTableWidgetItem);
            }
            item(row, column)->setSizeHint(preferred);
            setCellWidget(row, column, widget);
        }
        if (!fullWidth)
        {
            label->setSizeHint(QSize(fontMetrics().horizontalAdvance(entry.title) + 12, height));
        }
        setRowHeight(row, height);
    }
    _populated = true;
    _refreshSections();
    _refreshVisibility();
}

void ProcessingPropertyTable::setSectionsExpanded(bool expanded)
{
    for (auto& entry : _entries)
    {
        if (entry.button)
        {
            entry.expanded = expanded;
        }
    }
    _refreshSections();
    _refreshVisibility();
}

bool ProcessingPropertyTable::revealSection(const QString& key)
{
    for (auto& entry : _entries)
    {
        if (entry.section && entry.key == key && entry.row >= 0)
        {
            entry.expanded = true;
            for (int id = entry.parent; id != NoSection; id = _entries[id].parent)
            {
                _entries[id].expanded = true;
            }
            _refreshSections();
            _refreshVisibility();
            scrollTo(model()->index(entry.row, 0), QAbstractItemView::PositionAtTop);
            if (entry.button)
            {
                entry.button->setFocus();
            }
            return true;
        }
    }
    return false;
}

QHash<QString, bool> ProcessingPropertyTable::sectionStates() const
{
    QHash<QString, bool> states;
    for (const auto& entry : _entries)
    {
        if (entry.button)
        {
            states.insert(entry.key, entry.expanded);
        }
    }
    return states;
}

void ProcessingPropertyTable::clearRows()
{
    for (auto& entry : _entries)
    {
        for (int column = 0; column < 2; ++column)
        {
            auto* widget = entry.widgets[column].data();
            if (!widget)
            {
                continue;
            }
            if (entry.row >= 0)
            {
                removeCellWidget(entry.row, column);
            }
            delete widget;
        }
    }
    _entries.clear();
    _roots.clear();
    _order.clear();
    _populated = false;
    clearSpans();
    setRowCount(0);
}

ProcessingPropertyTable::Entry& ProcessingPropertyTable::_entry(int id)
{
    if (id < 0 || id >= _entries.size())
    {
        throw std::out_of_range("Invalid property entry ID");
    }
    return _entries[id];
}

void ProcessingPropertyTable::_checkParent(int parent) const
{
    if (parent != NoSection && (parent < 0 || parent >= _entries.size() || !_entries[parent].section))
    {
        throw std::invalid_argument("Invalid property section parent");
    }
}

void ProcessingPropertyTable::_checkBuilding() const
{
    if (_populated)
    {
        throw std::logic_error("Property rows are already populated");
    }
}

void ProcessingPropertyTable::_appendOrder(int id)
{
    _order.push_back(id);
    for (const int child : _entries[id].children)
    {
        _appendOrder(child);
    }
}

void ProcessingPropertyTable::_refreshSections()
{
    for (const auto& entry : _entries)
    {
        if (entry.button)
        {
            entry.button->setArrowType(entry.expanded ? Qt::DownArrow : Qt::RightArrow);
            entry.button->setAccessibleName(entry.caption);
            entry.button->setAccessibleDescription(entry.expanded ? tr("Expanded section. Activate to collapse.") :
                                                                    tr("Collapsed section. Activate to expand."));
        }
    }
}

void ProcessingPropertyTable::_refreshVisibility()
{
    if (!_populated)
    {
        return;
    }
    QVector<bool> descendantsVisible(_entries.size(), false);
    for (const int id : _order)
    {
        const auto& entry            = _entries[id];
        const bool  ancestorsVisible = entry.parent == NoSection || descendantsVisible[entry.parent];
        const bool  visible          = ancestorsVisible && (entry.section || entry.active);
        descendantsVisible[id]       = visible && (!entry.section || entry.expanded);
        setRowHidden(entry.row, !visible);
    }
}
