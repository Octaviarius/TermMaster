#pragma once
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QVariant>
#include <memory>
class CommandRegistry;
/** GUI-thread factory layouts and bounded persisted layout validation. */
class ActionLayouts final : public QObject
{
    Q_OBJECT
public:
    using Handle = std::shared_ptr<void>;
    explicit ActionLayouts(CommandRegistry& commands, QObject* parent = nullptr);
    void          define(const QString& target, const QVariantList& groups);
    void          allow(const QString& target, const QString& commandId);
    QStringList   commands(const QString& target) const;
    QVariantList  defaults(const QString& target) const;
    QVariantList  resolve(const QString& target, const QVariant& value) const;
    QString       validate(const QString& target, const QVariant& value) const;
    QString       owner(const QString& id) const;
    void          claim(const QString& id, const QString& owner);
    void          release(const QString& id);
    Handle        contribute(const QString& target, const QString& group, const QStringList& ids);
    Q_SIGNAL void changed();

private:
    QPointer<CommandRegistry>                  _commands;
    QMap<QString, QVariantList>                _defaults;
    QMap<QString, QSet<QString>>               _allowed;
    QMap<QString, QString>                     _owners;
    QMap<quint64, QPair<QString, QStringList>> _placements;
    QMap<quint64, QString>                     _placementGroups;
    quint64                                    _next = 0;
    void                                       _revoke(quint64 token);
};
