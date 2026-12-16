#pragma once

#include <QHash>
#include <QPointer>
#include <QTableWidget>
#include <QVector>

class QToolButton;

/** Flat property rows with logical section ancestry and persistent editor widgets. */
class ProcessingPropertyTable final : public QTableWidget
{
public:
    static constexpr int NoSection = -1;

    explicit ProcessingPropertyTable(QWidget* parent = nullptr);
    ~ProcessingPropertyTable() override;

    int                  addSection(int parent, const QString& stableKey, const QString& title, bool expanded = true);
    int                  addField(int parent, const QString& title, const QString& description = {});
    void                 setRowWidget(int entry, int column, QWidget* widget);
    void                 setFieldActive(int entry, bool active);
    void                 populate();
    bool                 revealSection(const QString& key);
    void                 setSectionsExpanded(bool expanded);
    QHash<QString, bool> sectionStates() const;
    void                 clearRows();

private:
    struct Entry
    {
        int                   parent   = NoSection;
        int                   row      = -1;
        bool                  section  = false;
        bool                  expanded = true;
        bool                  active   = true;
        QString               key;
        QString               title;
        QString               description;
        QString               caption;
        QVector<int>          children;
        QPointer<QWidget>     widgets[2];
        QPointer<QToolButton> button;
    };

    QVector<Entry> _entries;
    QVector<int>   _roots;
    QVector<int>   _order;
    bool           _populated = false;

    Entry& _entry(int id);
    void   _checkParent(int parent) const;
    void   _checkBuilding() const;
    void   _appendOrder(int id);
    void   _refreshSections();
    void   _refreshVisibility();
};
