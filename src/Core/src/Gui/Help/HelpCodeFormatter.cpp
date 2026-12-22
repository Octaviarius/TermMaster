#include <QColor>
#include <QFontDatabase>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <Termaster/Core/Gui/Help/HelpCodeFormatter.h>

namespace
{
enum class Token
{
    Keyword,
    String,
    Number,
    Comment,
    Name
};

QColor color(Token token, const QPalette& palette)
{
    switch (token)
    {
        case Token::Keyword:
            return palette.color(QPalette::Link);
        case Token::String:
            return palette.color(QPalette::Text);
        case Token::Number:
            return palette.color(QPalette::LinkVisited);
        case Token::Comment:
            return palette.color(QPalette::PlaceholderText);
        case Token::Name:
            return palette.color(QPalette::Accent);
    }
    return {};
}

void highlight(QTextDocument& document, int offset, const QString& source, QString language, const QPalette& palette)
{
    language          = language.toLower();
    const bool python = language == "python" || language == "py";
    const bool yaml   = language == "yaml" || language == "yml";
    if (!python && !yaml)
    {
        return;
    }

    static const QSet<QString>      keywords {"False",  "None",   "True",    "and",      "as",       "assert", "async",
                                              "await",  "break",  "class",   "continue", "def",      "del",    "elif",
                                              "else",   "except", "finally", "for",      "from",     "global", "if",
                                              "import", "in",     "is",      "lambda",   "nonlocal", "not",    "or",
                                              "pass",   "raise",  "return",  "try",      "while",    "with",   "yield",
                                              "match",  "case"};
    static const QSet<QString>      literals {"true", "false", "null", "~", "yes", "no", "on", "off"};
    static const QRegularExpression number(
        "(?:0[xX][0-9a-fA-F_]+|0[bB][01_]+|0[oO][0-7_]+|[0-9][0-9_]*(?:[.][0-9_]*)?(?:[eE][+-]?[0-9_]+)?)");
    const auto mark = [&](int start, int count, Token token) {
        QTextCursor cursor(&document);
        cursor.setPosition(offset + start);
        cursor.setPosition(offset + start + count, QTextCursor::KeepAnchor);
        QTextCharFormat format;
        format.setForeground(color(token, palette));
        if (token == Token::Keyword || token == Token::Name)
        {
            format.setFontWeight(QFont::DemiBold);
        }
        cursor.mergeCharFormat(format);
    };

    int  i            = 0;
    int  lineStart    = 0;
    int  scalarIndent = -1;
    bool expectName   = false;
    while (i < source.size())
    {
        const auto ch = source.at(i);
        if (i == lineStart && yaml && scalarIndent >= 0)
        {
            const auto end     = source.indexOf('\n', i);
            const int  lineEnd = end < 0 ? source.size() : end;
            int        first   = i;
            while (first < lineEnd && source.at(first) == ' ')
            {
                ++first;
            }
            if (first == lineEnd || first - lineStart > scalarIndent)
            {
                mark(i, lineEnd - i, Token::String);
                i = lineEnd;
                if (i >= source.size())
                {
                    break;
                }
            }
            else
            {
                scalarIndent = -1;
            }
        }
        if (source.at(i) == '\n')
        {
            lineStart = ++i;
            continue;
        }
        if (ch == '#' && (python || i == lineStart || source.at(i - 1).isSpace()))
        {
            const auto end   = source.indexOf('\n', i);
            const int  count = (end < 0 ? source.size() : end) - i;
            mark(i, count, Token::Comment);
            i += count;
            continue;
        }
        if (ch == '\'' || ch == '"')
        {
            const int  start   = i;
            const bool triple  = python && source.mid(i, 3) == QString(3, ch);
            i                 += triple ? 3 : 1;
            while (i < source.size())
            {
                if (source.at(i) == '\\' && (python || ch == '"'))
                {
                    i = qMin(i + 2, static_cast<int>(source.size()));
                }
                else if (triple && source.mid(i, 3) == QString(3, ch))
                {
                    i += 3;
                    break;
                }
                else if (!triple && source.at(i) == ch)
                {
                    ++i;
                    if (yaml && ch == '\'' && i < source.size() && source.at(i) == ch)
                    {
                        ++i;
                        continue;
                    }
                    break;
                }
                else if (!triple && source.at(i) == '\n')
                {
                    break;
                }
                else
                {
                    ++i;
                }
            }
            mark(start, i - start, Token::String);
            continue;
        }
        if (ch.isDigit() && (i == 0 || (!source.at(i - 1).isLetterOrNumber() && source.at(i - 1) != '_')))
        {
            const auto match = number.match(source,
                                            i,
                                            QRegularExpression::NormalMatch,
                                            QRegularExpression::AnchorAtOffsetMatchOption);
            if (match.hasMatch())
            {
                mark(i, match.capturedLength(), Token::Number);
                i += match.capturedLength();
                continue;
            }
        }
        if (yaml && (ch == '|' || ch == '>'))
        {
            int first = lineStart;
            while (first < source.size() && source.at(first) == ' ')
            {
                ++first;
            }
            scalarIndent = first - lineStart;
            mark(i++, 1, Token::Keyword);
            continue;
        }
        if (ch.isLetter() || ch == '_' || (yaml && (ch == '$' || ch == '&' || ch == '*' || ch == '!' || ch == '~')))
        {
            const int start = i++;
            while (i < source.size()
                   && (source.at(i).isLetterOrNumber() || source.at(i) == '_'
                       || (yaml && (source.at(i) == '-' || source.at(i) == '.'))))
            {
                ++i;
            }
            const auto word = source.mid(start, i - start);
            if (python && keywords.contains(word))
            {
                mark(start, i - start, Token::Keyword);
                expectName = word == "class" || word == "def";
            }
            else if (python && expectName)
            {
                mark(start, i - start, Token::Name);
                expectName = false;
            }
            else if (yaml)
            {
                int next = i;
                while (next < source.size() && source.at(next) == ' ')
                {
                    ++next;
                }
                if (next < source.size() && source.at(next) == ':'
                    && (next + 1 == source.size() || source.at(next + 1).isSpace() || source.at(next + 1) == '['
                        || source.at(next + 1) == '{'))
                {
                    mark(start, i - start, Token::Name);
                }
                else if (literals.contains(word.toLower()))
                {
                    mark(start, i - start, Token::Keyword);
                }
                else if (ch == '&' || ch == '*' || ch == '!')
                {
                    mark(start, i - start, Token::Name);
                }
            }
            continue;
        }
        if (python && ch == '@')
        {
            const int start = i++;
            while (i < source.size() && (source.at(i).isLetterOrNumber() || source.at(i) == '_' || source.at(i) == '.'))
            {
                ++i;
            }
            mark(start, i - start, Token::Name);
            continue;
        }
        ++i;
    }
}

void formatRange(QTextDocument&  document,
                 int             start,
                 const QString&  text,
                 const QString&  language,
                 const QPalette& palette)
{
    QTextCursor cursor(&document);
    cursor.setPosition(start);
    cursor.setPosition(start + text.size(), QTextCursor::KeepAnchor);
    QTextCharFormat format;
    format.setFont(HelpCodeFormatter::font(document.defaultFont().pointSizeF()),
                   QTextCharFormat::FontPropertiesSpecifiedOnly);
    format.setFontWeight(QFont::Normal);
    format.setFontItalic(false);
    format.setForeground(palette.color(QPalette::Text));
    cursor.mergeCharFormat(format);
    highlight(document, start, text, language, palette);
}
} // namespace

QJsonArray HelpCodeFormatter::codeBlocks(const QTextDocument& document)
{
    QJsonArray result;
    QString    language;
    QString    text;
    bool       active = false;
    const auto flush  = [&] {
        if (active)
        {
            result.append(QJsonObject {
                {"language", language},
                {    "text",     text}
            });
        }
        text.clear();
        active = false;
    };
    for (auto block = document.begin(); block.isValid(); block = block.next())
    {
        const auto format = block.blockFormat();
        if (!format.hasProperty(QTextFormat::BlockCodeFence))
        {
            flush();
            continue;
        }
        const auto nextLanguage = format.stringProperty(QTextFormat::BlockCodeLanguage);
        if (active && nextLanguage != language)
        {
            flush();
        }
        if (active)
        {
            text += '\n';
        }
        language  = nextLanguage;
        text     += block.text();
        active    = true;
    }
    flush();
    return result;
}

QFont HelpCodeFormatter::font(qreal pointSize)
{
    QFont      result   = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    const auto families = QFontDatabase::families();
    for (const auto& family : {QStringLiteral("Cascadia Mono"),
                               QStringLiteral("Consolas"),
                               QStringLiteral("DejaVu Sans Mono"),
                               QStringLiteral("Menlo")})
    {
        if (families.contains(family) && QFontDatabase::isFixedPitch(family)
            && QFontDatabase::isSmoothlyScalable(family))
        {
            result.setFamily(family);
            break;
        }
    }
    result.setStyleHint(QFont::Monospace);
    result.setFixedPitch(true);
    result.setPointSizeF(pointSize > 0 ? pointSize : 10.5);
    return result;
}

void HelpCodeFormatter::article(QTextDocument& document, const QJsonArray& blocks, const QPalette& palette)
{
    QTextCursor edit(&document);
    edit.beginEditBlock();

    QList<QPair<int, int>> inlineCode;
    for (auto block = document.begin(); block.isValid(); block = block.next())
    {
        for (auto it = block.begin(); !it.atEnd(); ++it)
        {
            const auto fragment = it.fragment();
            if (fragment.charFormat().fontFamilies().toStringList().contains("monospace"))
            {
                inlineCode.append({fragment.position(), fragment.length()});
            }
        }
    }
    for (const auto& range : inlineCode)
    {
        QTextCursor cursor(&document);
        cursor.setPosition(range.first);
        cursor.setPosition(range.first + range.second, QTextCursor::KeepAnchor);
        QTextCharFormat format;
        format.setFont(font(document.defaultFont().pointSizeF()), QTextCharFormat::FontPropertiesSpecifiedOnly);
        cursor.mergeCharFormat(format);
    }
    const auto plain = document.toPlainText();
    int        after = 0;
    for (const auto& entry : blocks)
    {
        const auto object = entry.toObject();
        const auto text   = object.value("text").toString();
        if (text.isEmpty() || text.size() > 256 * 1024)
        {
            continue;
        }
        const int start = plain.indexOf(text, after);
        if (start < 0)
        {
            continue;
        }
        formatRange(document, start, text, object.value("language").toString(), palette);
        after = start + text.size();
    }
    edit.endEditBlock();
}

void HelpCodeFormatter::example(QTextDocument& document, const QString& language, const QPalette& palette)
{
    document.setDefaultFont(font());
    QTextCursor edit(&document);
    edit.beginEditBlock();
    formatRange(document, 0, document.toPlainText(), language, palette);
    edit.endEditBlock();
}
