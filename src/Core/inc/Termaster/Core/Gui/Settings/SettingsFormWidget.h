#pragma once
#include <QIcon>
#include <QPointer>
#include <Termaster/Core/Gui/Settings/SettingsFormModel.h>
#include <Termaster/Core/Gui/Settings/SettingsWidgetRegistry.h>
#include <Termaster/Core/SettingsRegistry.h>
class QLabel;
class QCheckBox;
class QFormLayout;
class QGroupBox;
class QHBoxLayout;
class QToolButton;
class QVBoxLayout;

/** Scrollable view; model and registry are borrowed and must share the GUI thread. */
class SettingsFormWidget : public QWidget
{
    Q_OBJECT
public:
    SettingsFormWidget(SettingsFormModel&            model,
                       SettingsWidgetRegistry&       registry,
                       QWidget*                      parent = nullptr,
                       const SettingsRegistry::Page* page   = nullptr,
                       const QString&                owner  = {},
                       SettingsFormWidget*           shared = nullptr,
                       SettingsLayout::Scope         scope  = SettingsLayout::Scope::Application);
    /** Filters presentation without modifying the draft or validation state. */
    void                 setFilter(const QString& text);
    bool                 hasMatches() const;
    void                 focusFirstError();
    QStringList          visibleFields() const;
    SettingsFieldEditor* editor(const QString& key) const;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Group
    {
        QString      title;
        QGroupBox*   box  = nullptr;
        QFormLayout* form = nullptr;
    };
    struct Row
    {
        SettingsSchema::Field field;
        QWidget*              container = nullptr;
        QHBoxLayout*          controls  = nullptr;
        bool                  visible   = true;
    };
    static constexpr int                 _resetWidth = 20;
    SettingsWidgetRegistry&              _registry;
    QHash<QString, int>                  _positions;
    bool                                 _composed   = false;
    bool                                 _customBody = false;
    QVariant                             _selection;
    SettingsLayout::Scope                _scope;
    QHash<QString, QLabel*>              _sources;
    QIcon                                _resetIcon;
    QVariantMap                          _context;
    bool                                 _building = false;
    QHash<QString, Group>                _groups;
    QHash<QString, Row>                  _rows;
    QString                              _filter;
    QVBoxLayout*                         _body       = nullptr;
    QLabel*                              _empty      = nullptr;
    bool                                 _hasMatches = false;
    QPointer<SettingsFormModel>          _model;
    QHash<QString, SettingsFieldEditor*> _editors;
    QHash<QString, QLabel*>              _errors;
    QHash<QString, QCheckBox*>           _presence;
    QHash<QString, QToolButton*>         _resets;
    QHash<QObject*, QToolButton*>        _resetControls;
    QLabel*                              _summary   = nullptr;
    bool                                 _updating  = false;
    SettingsFieldEditor*                 _auxiliary = nullptr;
    void                                 _ensureActiveRows();
    void                                 _addField(const SettingsSchema::Field& field, int row);
    void                                 _refreshContext();
    void                                 _refresh(const QString& key);
    QToolButton*                         _createReset(const Row& row, SettingsFieldEditor* editorWidget);
    void                                 _refreshState(const QString& key);
    void                                 _refreshErrors();
    void                                 _applyFilter();
};
