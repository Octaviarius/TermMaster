#pragma once

#include <QDialog>
#include <QList>
#include <Termaster/Core/Help/HelpSource.h>
#include <Termaster/Core/Settings.h>
#include <Termaster/Core/SettingsOverlay.h>
#include <Termaster/Core/SettingsRegistry.h>
#include <functional>
#include <memory>
#include <variant>
class PluginManager;
class QStandardItem;

class SettingsSchema;
class SettingsWidgetRegistry;
class SettingsFormModel;
class SettingsFormWidget;
class QComboBox;
class QLabel;
class QDialogButtonBox;
class QLineEdit;
class QTreeView;
class QStackedWidget;
class QStandardItemModel;
class QSortFilterProxyModel;

/** Owns settings page drafts; the application callback persists their borrowed owners. */
class SettingsDialog final : public QDialog
{
    Q_OBJECT
public:
    using Target = std::variant<Settings::Node, SettingsOverlay>;
    using Bind   = std::function<Target(const SettingsRegistry::Binding&)>;
    SettingsDialog(SettingsWidgetRegistry& registry, std::function<bool(QString*)> persist, QWidget* parent = nullptr);
    ~SettingsDialog() override;
    using Project = std::function<SettingsRegistry::Tree(const SettingsRegistry&)>;
    void observe(PluginManager& manager, Project project, Bind bind);
    void refreshTree();
    void switchTarget();
    void setTree(const SettingsRegistry::Tree& tree, const Bind& bind);
    void addPage(const QString&                        id,
                 const QString&                        category,
                 const QString&                        title,
                 const QString&                        description,
                 std::shared_ptr<const SettingsSchema> schema,
                 Settings::Node                        target);
    void addPage(const QString&                        id,
                 const QString&                        category,
                 const QString&                        title,
                 const QString&                        description,
                 std::shared_ptr<const SettingsSchema> schema,
                 SettingsOverlay                       target);
    /** Alternative forms share one navigation entry; inactive drafts are retained and never applied. */
    void               addPageVariant(const QString&                        id,
                                      const QString&                        choice,
                                      const QString&                        label,
                                      std::shared_ptr<const SettingsSchema> schema,
                                      SettingsOverlay                       target);
    QString            pageChoice(const QString& id) const;
    void               setPageChoice(const QString& id, const QString& choice);
    void               setVisible(bool visible) override;
    bool               hasHeightForWidth() const override;
    bool               selectPage(const QString& id);
    QString            currentPage() const;
    HelpSource::Topic  helpContext() const;
    SettingsFormModel* pageModel(const QString& id, const QString& node = {});
    void               refreshInheritedValues();
    Q_SIGNAL void      closing();
    Q_SIGNAL void      applied();
    Q_SIGNAL void      helpRequested();

private:
    struct Variant
    {
        QString                               choice;
        std::shared_ptr<const SettingsSchema> schema;
        Target                                target;
        SettingsFormModel*                    model = nullptr;
        SettingsFormWidget*                   form  = nullptr;
        std::shared_ptr<const SettingsSchema> origin;
        QString                               owner;
        QString                               provider;
    };
    struct Page
    {
        QString                id;
        QString                category;
        QString                title;
        QString                description;
        QStandardItem*         item;
        QWidget*               widget;
        QList<Variant>         variants;
        QComboBox*             choices = nullptr;
        QString                originalChoice;
        int                    selected = 0;
        SettingsRegistry::Page layout;

        bool composed() const
        {
            return !layout.metadata.id.isEmpty();
        }
        bool dirty() const;

        Variant& active()
        {
            return variants[selected];
        }
        const Variant& active() const
        {
            return variants.at(selected);
        }
    };
    enum Role
    {
        PageIdRole = Qt::UserRole + 1,
        SearchRole,
        CategoryIdRole
    };

    SettingsWidgetRegistry&               _registry;
    std::function<bool(QString*)>         _persist;
    Project                               _project;
    Bind                                  _bind;
    PluginManager*                        _manager = nullptr;
    QHash<const SettingsSchema*, Variant> _inactive;
    bool                                  _switching = false;
    QList<Page>                           _pages;
    QHash<QString, qsizetype>             _pageIndex;
    QLineEdit*                            _search;
    QTreeView*                            _tree;
    QStandardItemModel*                   _treeModel;
    QSortFilterProxyModel*                _filter;
    QStackedWidget*                       _stack;
    QWidget*                              _empty;
    QLabel*                               _error;
    QDialogButtonBox*                     _buttons;
    SettingsLayout::Scope                 _scope              = SettingsLayout::Scope::Application;
    bool                                  _pendingPersistence = false;
    bool                                  _initialGeometrySet = false;

    void               _checkPage(const QString&                               id,
                                  const QString&                               category,
                                  const QString&                               title,
                                  const std::shared_ptr<const SettingsSchema>& schema) const;
    void               _addPage(const QString&                    id,
                                const QString&                    category,
                                const QString&                    title,
                                const QString&                    description,
                                Variant                           variant,
                                const SettingsRegistry::Category* section    = nullptr,
                                const SettingsRegistry::Page*     navigation = nullptr);
    void               _indexPage(Page& page);
    SettingsFormModel* _ensureModel(Page& page, Variant& variant);
    bool               _materialize(Page& page);
    void               _fitToScreen();
    void               _filterPages();
    void               _showSelection();
    bool               _apply();
    void               _updateButtons();
};
