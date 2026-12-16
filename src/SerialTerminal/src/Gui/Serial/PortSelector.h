#pragma once
#include "../../PortClassification.h"

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QIcon>
#include <QPointer>
#include <QStyle>
#include <QThread>
#include <QTimer>
#include <QWidget>
#include <Termaster/Core/Plugin/PluginHost.h>
class QComboBox;
class QLabel;

class PortModel final : public QAbstractListModel
{
public:
    enum Role
    {
        SerialRole = Qt::UserRole + 1
    };

    struct Port
    {
        QString                    name;
        QString                    location;
        QString                    description;
        QString                    manufacturer;
        QString                    serial;
        QString                    identifiers;
        PortClassification::Result classification;
        bool                       operator==(const Port& other) const;
    };
    /** Shared only within one plugin registration, on the GUI thread. */
    struct Icons
    {
        QPointer<QStyle>  style;
        qint64            paletteKey = 0;
        QHash<int, QIcon> standard;
    };
    explicit PortModel(QObject* parent = nullptr, std::shared_ptr<Icons> icons = {});
    void               invalidateIcons();
    int                rowCount(const QModelIndex& parent = {}) const override;
    QVariant           data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    void               setPorts(QList<Port> ports, const QString& configured);
    const Port*        port(int row) const;
    static QList<Port> availablePorts();

private:
    QList<Port>            _ports;
    std::shared_ptr<Icons> _icons;
};

/** Widget-owned polling; injected inventories never enumerate hardware. */
class PortSelector final : public QWidget, public PluginHost::FieldEditor
{
public:
    using Inventory = std::function<QList<PortModel::Port>()>;
    explicit PortSelector(const QVariantMap&                options,
                          QWidget*                          parent    = nullptr,
                          Inventory                         inventory = {},
                          std::shared_ptr<PortModel::Icons> icons     = {});
    ~PortSelector() override;
    QWidget* widget() override;
    QVariant value() const override;
    void     setValue(const QVariant& value) override;
    void     setChangedCallback(std::function<void()> callback) override;
    void     refresh();

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    bool event(QEvent* event) override;

private:
    PortModel*             _model;
    QComboBox*             _combo;
    QLabel*                _details;
    QTimer                 _timer;
    QElapsedTimer          _lastRequest;
    int                    _interval = 1000;
    Inventory              _inventory;
    QThread*               _worker = nullptr;
    QList<PortModel::Port> _snapshot;

    std::function<void()> _changed;
    void                  _applySnapshot();
    void                  _updateDetails();
};
