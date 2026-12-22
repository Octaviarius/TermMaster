#pragma once

#include <QFont>
#include <QJsonArray>
#include <QPalette>
#include <QString>

class QTextDocument;

/** Read-only help code presentation; never imports or executes source. */
class HelpCodeFormatter final
{
public:
    /** Captures fenced code before Markdown is exported to HTML. */
    static QJsonArray codeBlocks(const QTextDocument& document);
    /** Chooses an installed, scalable fixed-pitch font. */
    static QFont font(qreal pointSize = 10.5);
    /** Styles compiled article blocks without changing text or document links. */
    static void article(QTextDocument& document, const QJsonArray& blocks, const QPalette& palette);
    /** Styles a standalone, read-only example using the same lexer and font. */
    static void example(QTextDocument& document, const QString& language, const QPalette& palette);
};
