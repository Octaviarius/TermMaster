#include <QBuffer>
#include <QImageReader>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <Termaster/Core/Help/NodeDocumentation.h>

namespace
{
constexpr int textLimit = 256 * 1024;
bool          validId(const QString& value)
{
    static const QRegularExpression id("^[a-zA-Z0-9_][a-zA-Z0-9_.-]{0,255}$");
    return id.match(value).hasMatch();
}

bool validAsset(const QString& path, const QString& encoded)
{
    static const QRegularExpression file("^[a-zA-Z0-9_./ -]+\\.(png|jpe?g)$",
                                         QRegularExpression::CaseInsensitiveOption);
    if (!file.match(path).hasMatch() || path.startsWith('/') || path.split('/').contains("..")
        || encoded.size() > 12 * 1024 * 1024)
    {
        return false;
    }
    QBuffer buffer;
    buffer.setData(QByteArray::fromBase64(encoded.toLatin1(), QByteArray::AbortOnBase64DecodingErrors));
    if (!buffer.open(QIODevice::ReadOnly))
    {
        return false;
    }
    QImageReader reader(&buffer);
    const auto   format = reader.format();
    if (format != "png" && format != "jpeg")
    {
        return false;
    }
    const auto size = reader.size();
    return !size.isEmpty() && size.width() <= 8192 && size.height() <= 8192
        && qint64(size.width()) * size.height() <= 16000000;
}
} // namespace

QJsonArray NodeDocumentation::sections(const QString& body, QString* diagnostic)
{
    QJsonArray    parts;
    QSet<QString> seen;
    QStringList   prose;
    auto          flush = [&] {
        const auto text = prose.join('\n').trimmed();
        if (!text.isEmpty())
        {
            parts.append(QJsonObject {
                {"kind", "markdown"},
                {"text",       text}
            });
        }
        prose.clear();
    };
    static const QRegularExpression marker("^\\{\\{node\\.([a-zA-Z0-9_-]+)\\}\\}\\s*$");
    static const QRegularExpression fence("^ {0,3}([~]{3,}|[\\x60]{3,})");
    const QStringList               kinds {"diagram", "parameters", "inputs", "outputs", "configuration", "related"};
    QString                         delimiter;
    int                             insertion = -1;
    const auto                      lines     = body.split('\n');
    for (qsizetype i = 0; i < lines.size(); ++i)
    {
        const auto& line  = lines[i];
        const auto  token = fence.match(line).captured(1);
        if (!delimiter.isEmpty())
        {
            if (token.startsWith(delimiter) && line.trimmed() == token)
            {
                delimiter.clear();
            }
        }
        else if (!token.isEmpty())
        {
            delimiter = token;
        }
        else
        {
            if (insertion < 0 && line.startsWith("## ") && line.trimmed().compare("## Usage", Qt::CaseInsensitive) != 0)
            {
                flush();
                insertion = parts.size();
            }
            const auto match = marker.match(line);
            if (match.hasMatch() && (i == 0 || lines[i - 1].trimmed().isEmpty())
                && (i + 1 == lines.size() || lines[i + 1].trimmed().isEmpty()))
            {
                const auto kind = match.captured(1);
                if (kinds.contains(kind) && !seen.contains(kind))
                {
                    flush();
                    parts.append(QJsonObject {
                        {"kind", kind}
                    });
                    seen.insert(kind);
                    continue;
                }
                if (diagnostic)
                {
                    *diagnostic = "Unknown or repeated node directive: " + kind;
                }
                if (seen.contains(kind))
                {
                    continue;
                }
            }
        }
        prose.append(line);
    }
    flush();
    if (!seen.contains("parameters"))
    {
        parts.insert(insertion < 0 ? parts.size() : insertion,
                     QJsonObject {
                         {"kind", "parameters"}
        });
    }
    if (!seen.contains("diagram"))
    {
        parts.prepend(QJsonObject {
            {"kind", "diagram"}
        });
    }
    if (!seen.contains("related"))
    {
        parts.append(QJsonObject {
            {"kind", "related"}
        });
    }
    return parts;
}

void NodeDocumentation::attach(QJsonObject& node, const QJsonObject& record)
{
    if (record.isEmpty())
    {
        return;
    }
    auto fail = [&](const QString& why) { node.insert("documentationError", why); };
    if (record.value("version").toInt() != 1 || record.value("type") != "termaster.node-documentation"
        || !record.value("content").isObject() || record.value("description").toString().isEmpty())
    {
        return fail("Invalid node documentation envelope");
    }
    auto       content = record.value("content").toObject();
    const auto body    = content.value("body").toString();
    const auto notes   = content.value("fields").toObject();
    const auto assets  = content.value("assets").toObject();
    if (!content.value("body").isString() || !content.value("fields").isObject() || !content.value("related").isArray()
        || !content.value("assets").isObject() || assets.size() > 64 || notes.size() > 4096
        || content.value("related").toArray().size() > 256)
    {
        return fail("Invalid node documentation content");
    }
    qsizetype     bytes  = body.toUtf8().size();
    auto          fields = node.value("fields").toArray();
    QSet<QString> keys;
    for (qsizetype i = 0; i < fields.size(); ++i)
    {
        auto       field = fields.at(i).toObject();
        const auto key   = field.value("key").toString();
        keys.insert(key);
        if (notes.contains(key))
        {
            field.insert("notes", notes.value(key));
            fields[i] = field;
        }
    }
    for (auto it = notes.begin(); it != notes.end(); ++it)
    {
        if (!keys.contains(it.key()) || !it.value().isString())
        {
            return fail("Invalid property notes: " + it.key());
        }
        bytes += it.value().toString().toUtf8().size();
    }
    if (bytes > textLimit)
    {
        return fail("Node documentation exceeds 256 KiB");
    }
    for (auto it = assets.begin(); it != assets.end(); ++it)
    {
        const auto data  = it.value().toString();
        bytes           += data.size();
        if (bytes > 16 * 1024 * 1024 || !validAsset(it.key(), data))
        {
            return fail("Invalid node image: " + it.key());
        }
    }
    const auto guide = content.value("guide").toString();
    if (!guide.isEmpty() && !validId(guide))
    {
        return fail("Invalid guide ID");
    }
    QJsonArray related;
    for (const auto& item : content.value("related").toArray())
    {
        if (!validId(item.toString()))
        {
            return fail("Invalid related node ID");
        }
        if (item != node.value("id") && !related.contains(item))
        {
            related.append(item);
        }
    }
    QString error;
    sections(body, &error);
    if (!error.isEmpty())
    {
        fail(error);
    }
    node.insert("body", body);
    node.insert("related", related);
    node.insert("assets", assets);
    if (!guide.isEmpty())
    {
        node.insert("guide", guide);
    }
    node.insert("fields", fields);
}

QString NodeDocumentation::staticText(const QJsonObject& node)
{
    QStringList paragraphs {node.value("description").toString()};
    for (const auto& part : sections(node.value("body").toString()))
    {
        if (part.toObject().value("kind") == "markdown")
        {
            paragraphs.append(part.toObject().value("text").toString());
        }
    }
    for (const auto& field : node.value("fields").toArray())
    {
        const auto notes = field.toObject().value("notes").toString();
        if (!notes.isEmpty())
        {
            paragraphs.append("### " + field.toObject().value("title").toString() + "\n\n" + notes);
        }
    }
    for (const auto& id : node.value("related").toArray())
    {
        paragraphs.append("[" + id.toString() + "](help:processor." + id.toString() + ")");
    }
    return paragraphs.join("\n\n");
}
