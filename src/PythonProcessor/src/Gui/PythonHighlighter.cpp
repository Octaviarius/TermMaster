#include "PythonHighlighter.h"

#include <QColor>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextDocument>
namespace
{
class PythonHighlighter final : public QSyntaxHighlighter
{
public:
    explicit PythonHighlighter(QTextDocument* document) : QSyntaxHighlighter(document)
    {
    }

protected:
    void highlightBlock(const QString& text) override
    {
        const auto mark = [this, &text](const QString& expression, QColor color) {
            auto matches = QRegularExpression(expression).globalMatch(text);
            while (matches.hasNext())
            {
                const auto match = matches.next();
                setFormat(match.capturedStart(), match.capturedLength(), color);
            }
        };
        mark(
            "\\b(False|None|True|and|as|assert|async|await|break|class|continue|def|del|elif|else|except|finally|for|from|global|if|import|in|is|lambda|nonlocal|not|or|pass|raise|return|try|while|with|yield|match|case)\\b",
            QColor("#7961b8"));
        mark("\\b(?:0[xX][0-9a-fA-F_]+|0[bB][01_]+|[0-9][0-9_]*(?:\\.[0-9_]*)?(?:[eE][+-]?[0-9_]+)?)\\b",
             QColor("#397cb3"));
        mark("@[A-Za-z_][A-Za-z_0-9.]*", QColor("#b77b29"));
        int state = previousBlockState();
        int i     = 0;
        setCurrentBlockState(0);
        while (i < text.size())
        {
            const int start = i;
            if (state == 1 || state == 2)
            {
                const QString delimiter = state == 1 ? QStringLiteral("'''") : QStringLiteral("\"\"\"");
                const int     end       = text.indexOf(delimiter, i);
                if (end < 0)
                {
                    setFormat(i, text.size() - i, QColor("#44854a"));
                    setCurrentBlockState(state);
                    return;
                }
                i     = end + 3;
                state = 0;
                setFormat(start, i - start, QColor("#44854a"));
                continue;
            }
            if (text[i] == '#')
            {
                setFormat(i, text.size() - i, QColor("#879187"));
                break;
            }
            if (text[i] != '\'' && text[i] != '"')
            {
                ++i;
                continue;
            }
            const QChar quote = text[i];
            if (text.mid(i, 3) == QString(3, quote))
            {
                i             += 3;
                const int end  = text.indexOf(QString(3, quote), i);
                if (end < 0)
                {
                    setFormat(start, text.size() - start, QColor("#44854a"));
                    setCurrentBlockState(quote == '\'' ? 1 : 2);
                    return;
                }
                i = end + 3;
            }
            else
            {
                ++i;
                while (i < text.size())
                {
                    if (text[i] == '\\')
                    {
                        i += 2;
                        continue;
                    }
                    if (text[i++] == quote)
                    {
                        break;
                    }
                }
            }
            setFormat(start, i - start, QColor("#44854a"));
        }
    }
};
} // namespace
QSyntaxHighlighter* createPythonHighlighter(QTextDocument* document)
{
    return new PythonHighlighter(document);
}
