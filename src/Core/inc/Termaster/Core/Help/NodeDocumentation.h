#pragma once

#include <QJsonArray>
#include <QJsonObject>

/** Normalizes authored node articles for the compiler and the offline reader. */
class NodeDocumentation
{
public:
    static void       attach(QJsonObject& node, const QJsonObject& record);
    static QJsonArray sections(const QString& body, QString* diagnostic = nullptr);
    static QString    staticText(const QJsonObject& node);
};
