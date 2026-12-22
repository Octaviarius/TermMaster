#pragma once

#include <QStyle>
#include <QStyledItemDelegate>

/** Add spacing without fixing item colors to the palette active when the view opened. */
class SettingsTreeDelegate final : public QStyledItemDelegate
{
public:
    enum
    {
        GroupRole = Qt::UserRole + 20,
        AssignedRole
    };
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        return QStyledItemDelegate::sizeHint(option, index) + QSize(6, 10);
    }

protected:
    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        // The current page stays highlighted while focus moves to its editors.
        if (option->state.testFlag(QStyle::State_Selected))
        {
            option->state |= QStyle::State_Active;
            for (const auto role : {QPalette::Highlight, QPalette::HighlightedText})
            {
                option->palette.setBrush(QPalette::Inactive, role, option->palette.brush(QPalette::Active, role));
            }
        }
        if (index.data(SettingsTreeDelegate::GroupRole).toBool())
        {
            option->backgroundBrush = option->palette.brush(QPalette::AlternateBase);
        }
        if (index.data(SettingsTreeDelegate::AssignedRole).toBool())
        {
            option->palette.setBrush(QPalette::Text, option->palette.brush(QPalette::Disabled, QPalette::Text));
        }
    }
};
