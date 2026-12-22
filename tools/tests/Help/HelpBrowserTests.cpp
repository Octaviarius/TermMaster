#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontInfo>
#include <QHelpContentWidget>
#include <QHelpEngine>
#include <QHelpLink>
#include <QHelpSearchEngine>
#include <QHelpSearchQueryWidget>
#include <QHelpSearchResult>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScopeGuard>
#include <QSet>
#include <QSignalSpy>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextImageFormat>
#include <QToolButton>
#include <QTreeWidget>
#include <QtTest>
#include <Termaster/Core/Gui/Help/HelpBrowser.h>
#include <Termaster/Core/Gui/Help/HelpCodeFormatter.h>
#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
#include <Termaster/Core/Gui/Settings/SettingsFormModel.h>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <Termaster/Core/Help/NodeDocumentation.h>
#include <Termaster/Core/Help/NodeReference.h>
namespace
{
QString mainDocumentation()
{
    return QString::fromUtf8(HELP_MAIN_QCH);
}

QString pluginDocumentation()
{
    return QString::fromUtf8(HELP_PLUGIN_QCH);
}

QTextBrowser* reader(HelpBrowser& browser)
{
    return browser.findChild<QTextBrowser*>(QStringLiteral("helpText"));
}

bool clickTextLink(QTextBrowser& text, const QString& label)
{
    auto cursor = text.document()->find(label);
    if (cursor.isNull())
    {
        return false;
    }

    cursor.setPosition(cursor.selectionStart() + qMin(2, static_cast<int>(label.size()) - 1));
    text.setTextCursor(cursor);
    text.ensureCursorVisible();
    QApplication::processEvents();
    const auto position = text.cursorRect(cursor).center();
    if (text.anchorAt(position).isEmpty())
    {
        return false;
    }

    QTest::mouseClick(text.viewport(), Qt::LeftButton, Qt::NoModifier, position);
    return true;
}
} // namespace

class HelpBrowserTests : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void compiledMetadataAndNativeReference();
    void nativeFullTextSearch();
    void nodeReference();
    void nodeCatalogCoverage();
    void authoredNodeSections();
    void fencedCodeExtractionAndLexing();
    void compiledAndExampleCodeFormatting();
    void livePalette();
    void allCompiledCodeBlocksRetainText();
    void groupedSingleClickNavigation();
    void isolatedNativePreview();
    void imagesFitArticleWidth();
    void allBuiltinPreviews();
    void captureReferencePages();
    void findAndHistory();
    void disabledPluginDocumentationAndRemoval();
    void ownedCompiledSnapshots();
    void missingTopicsAndInvalidDocumentation();
    void blocksUnsafeResourcesAndRequiresExplicitExternalClick();
    void cancelsOwnedWorkersBeforeCollectionRemoval();
};

void HelpBrowserTests::initTestCase()
{
    QVERIFY2(QFileInfo::exists(mainDocumentation()), qPrintable(mainDocumentation()));
    QVERIFY2(QFileInfo::exists(pluginDocumentation()), qPrintable(pluginDocumentation()));
    QVERIFY(!QHelpEngine::namespaceName(mainDocumentation()).isEmpty());
    QVERIFY(!QHelpEngine::namespaceName(pluginDocumentation()).isEmpty());
}

namespace
{
QTextCharFormat characterFormat(QTextDocument& document, const QString& text)
{
    const int position = document.toPlainText().indexOf(text);
    if (position < 0)
    {
        return {};
    }
    QTextCursor cursor(&document);
    cursor.setPosition(position);
    cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    return cursor.charFormat();
}

void verifyMonospace(const QTextCharFormat& format)
{
    // The offscreen platform has no installed fonts on this Windows kit.
    // Actual glyph metrics are verified by the same tests on the native platform.
    if (QFontDatabase::families().isEmpty())
    {
        QVERIFY(format.font().fixedPitch());
        return;
    }
    const QFontInfo info(format.font());
    QVERIFY2(info.fixedPitch(), qPrintable(info.family()));
    const QFontMetricsF metrics(format.font());
    QVERIFY(qAbs(metrics.horizontalAdvance("iiii") - metrics.horizontalAdvance("WWWW")) < 0.1);
}
} // namespace

void HelpBrowserTests::fencedCodeExtractionAndLexing()
{
    const QString markdown
        = "# Article\n\n```python\nfrom pathlib import Path\nvalue = \"# not a comment\"\n# comment\n```\n\nBody\n\n```yaml\nenabled: true\nnote: |\n  # scalar text\n# comment\n```\n";
    QTextDocument source;
    source.setMarkdown(markdown);
    const auto blocks = HelpCodeFormatter::codeBlocks(source);
    QCOMPARE(blocks.size(), 2);
    QCOMPARE(blocks.first().toObject().value("language").toString(), QString("python"));
    QCOMPARE(blocks.last().toObject().value("language").toString(), QString("yaml"));
    QVERIFY(blocks.first().toObject().value("text").toString().contains("\n# comment"));
    for (bool dark : {false, true})
    {
        QPalette colors;
        colors.setColor(QPalette::Text, dark ? Qt::white : Qt::black);
        colors.setColor(QPalette::Link, dark ? Qt::cyan : Qt::blue);
        colors.setColor(QPalette::LinkVisited, dark ? Qt::yellow : Qt::darkYellow);
        colors.setColor(QPalette::Accent, dark ? Qt::green : Qt::darkGreen);
        colors.setColor(QPalette::PlaceholderText, Qt::gray);
        QTextDocument python;
        const QString pythonText
            = "from pathlib import Path\nvalue = \"# string\"\n# comment\ntext = \"\"\"multi\n# still string\n\"\"\"\ncount = 123\n";
        python.setPlainText(pythonText);
        HelpCodeFormatter::example(python, "python", colors);
        QCOMPARE(python.toPlainText(), pythonText);
        verifyMonospace(characterFormat(python, "from"));
        const auto keyword = characterFormat(python, "from").foreground().color();
        const auto comment = characterFormat(python, "# comment").foreground().color();
        const auto quoted  = characterFormat(python, "# string").foreground().color();
        QCOMPARE(keyword, colors.color(QPalette::Link));
        QCOMPARE(comment, colors.color(QPalette::PlaceholderText));
        QCOMPARE(quoted, colors.color(QPalette::Text));
        QVERIFY(keyword != comment);
        QVERIFY(quoted != comment);
        QCOMPARE(characterFormat(python, "# still string").foreground().color(), quoted);
        QVERIFY(characterFormat(python, "123").foreground().color() != keyword);

        QTextDocument yaml;
        const QString yamlText
            = "enabled: true\ncount: 123\nquoted: \"# string\"\nnote: |\n  # scalar text\n# comment\nnext: false\n";
        yaml.setPlainText(yamlText);
        HelpCodeFormatter::example(yaml, "yaml", colors);
        QCOMPARE(yaml.toPlainText(), yamlText);
        verifyMonospace(characterFormat(yaml, "enabled"));
        QVERIFY(characterFormat(yaml, "enabled").foreground().color()
                != characterFormat(yaml, "true").foreground().color());
        QCOMPARE(characterFormat(yaml, "# scalar text").foreground().color(),
                 characterFormat(yaml, "# string").foreground().color());
        QVERIFY(characterFormat(yaml, "# comment").foreground().color()
                != characterFormat(yaml, "# string").foreground().color());
        QCOMPARE(characterFormat(yaml, "next").foreground().color(),
                 characterFormat(yaml, "enabled").foreground().color());
    }
}

void HelpBrowserTests::compiledAndExampleCodeFormatting()
{
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
    QVERIFY(browser.openTopic("widget.hexInteger"));
    auto* article = reader(browser)->document();
    QVERIFY(article->toPlainText().contains("version: 1\ntype: termaster.settings-schema"));
    verifyMonospace(characterFormat(*article, "version:"));
    verifyMonospace(characterFormat(*article, "from pathlib"));
    QVERIFY(characterFormat(*article, "version:").foreground().color()
            != characterFormat(*article, "from pathlib").foreground().color());
    auto* example = browser.findChild<QPlainTextEdit*>("helpExample");
    QVERIFY(example);
    QVERIFY(example->isReadOnly());
    verifyMonospace(characterFormat(*example->document(), "from pathlib"));
    QCOMPARE(characterFormat(*example->document(), "from pathlib").foreground().color(),
             characterFormat(*article, "from pathlib").foreground().color());
    const auto original = example->toPlainText();
    browser.findChild<QToolButton*>("helpCopyExample")->click();
    QCOMPARE(QApplication::clipboard()->text(), original);
    QVERIFY(browser.openTopic("widget.terminalPreview"));
    verifyMonospace(characterFormat(*example->document(), "version:"));
    QCOMPARE(characterFormat(*example->document(), "version:").foreground().color(),
             characterFormat(*article, "version:").foreground().color());
    reader(browser)->backward();
    QCOMPARE(browser.currentTopic(), QString("widget.hexInteger"));
    verifyMonospace(characterFormat(*article, "from pathlib"));
    QCOMPARE(example->toPlainText(), original);
    browser.openGenerated("generated-syntax", "Generated", "```python\nreturn 42\n```\n");
    verifyMonospace(characterFormat(*article, "return"));
    QVERIFY(characterFormat(*article, "return").foreground().color()
            != characterFormat(*article, "42").foreground().color());
}

void HelpBrowserTests::livePalette()
{
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
    QVERIFY(browser.openTopic("widget.hexInteger"));
    auto* text    = reader(browser);
    auto* example = browser.findChild<QPlainTextEdit*>("helpExample");
    QVERIFY(text && example);
    const auto source = example->toPlainText();
    text->setTextCursor(text->document()->find("from pathlib"));
    auto colors = browser.palette();
    colors.setColor(QPalette::Link, Qt::darkMagenta);
    colors.setColor(QPalette::Base, Qt::lightGray);
    browser.setPalette(colors);
    QCOMPARE(text->textCursor().selectedText(), QString("from pathlib"));
    QCOMPARE(example->toPlainText(), source);
    QCOMPARE(characterFormat(*text->document(), "from pathlib").foreground().color(), colors.color(QPalette::Link));
    QCOMPARE(characterFormat(*example->document(), "from pathlib").foreground().color(), colors.color(QPalette::Link));
    browser.openGenerated("palette", "Palette", "```python\nreturn 42\n```");
    colors.setColor(QPalette::Link, Qt::darkCyan);
    browser.setPalette(colors);
    QCOMPARE(characterFormat(*text->document(), "return").foreground().color(), colors.color(QPalette::Link));
    text->backward();
    QCOMPARE(browser.currentTopic(), QString("widget.hexInteger"));
    QCOMPARE(example->toPlainText(), source);
}

void HelpBrowserTests::allCompiledCodeBlocksRetainText()
{
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
#ifdef HELP_PYTHON_QCH
    QVERIFY(browser.addDocumentation(QString::fromUtf8(HELP_PYTHON_QCH)));
#endif
    int count = 0;
    for (const auto& nameSpace : browser.namespaces())
    {
        const QUrl index("qthelp://" + nameSpace + "/doc/navigation.json");
        const auto topics = QJsonDocument::fromJson(browser.engine().fileData(index))
                                .object()
                                .value("content")
                                .toObject()
                                .value("topics")
                                .toArray();
        for (const auto& item : topics)
        {
            const auto topic  = item.toObject();
            const auto blocks = topic.value("codeBlocks").toArray();
            if (blocks.isEmpty())
            {
                continue;
            }
            QVERIFY(browser.openTopic(topic.value("id").toString()));
            for (const auto& item : blocks)
            {
                const auto block    = item.toObject();
                const auto language = block.value("language").toString();
                if (language != "python" && language != "yaml")
                {
                    continue;
                }
                const auto code = block.value("text").toString();
                QVERIFY2(reader(browser)->toPlainText().contains(code),
                         qPrintable(topic.value("id").toString() + ": " + code.left(80)));
                verifyMonospace(characterFormat(*reader(browser)->document(), code));
                ++count;
            }
        }
    }
    QVERIFY(count >= 20);
}

void HelpBrowserTests::compiledMetadataAndNativeReference()
{
    HelpBrowser browser;
    QString     error;
    QVERIFY2(browser.addDocumentation(mainDocumentation(), &error), qPrintable(error));
    QVERIFY(error.isEmpty());
    QCOMPARE(browser.namespaces(), QStringList {QHelpEngine::namespaceName(mainDocumentation())});
    QVERIFY(!browser.engine().documentsForIdentifier(QStringLiteral("index")).isEmpty());
    QVERIFY(!browser.engine().documentsForIdentifier(QStringLiteral("processing.lineflow")).isEmpty());
    QVERIFY(!browser.engine().documentsForIdentifier(QStringLiteral("processor.native.timestamp")).isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(browser.engine().contentModel()->rowCount() > 0, 10000);

    QVERIFY(browser.openTopic(QStringLiteral("processor.native.timestamp")));
    QCOMPARE(browser.currentTopic(), QStringLiteral("processor.native.timestamp"));
    auto* text = reader(browser);
    QVERIFY(text);
    QCOMPARE(text->source().scheme(), QStringLiteral("qthelp"));
    const auto reference = text->toPlainText();
    QVERIFY(reference.contains(QStringLiteral("Parameters")));
    QVERIFY(reference.contains(QStringLiteral("Date and time format")));
    QVERIFY(reference.contains(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")));
    QVERIFY(reference.contains(QStringLiteral("Required:")));
    QVERIFY(reference.contains(QStringLiteral("Default:")));
    QVERIFY(reference.contains(QStringLiteral("enum:")));
    QVERIFY(reference.contains(QStringLiteral("local")));
    QVERIFY(reference.contains(QStringLiteral("utc")));
    QVERIFY(reference.contains(QStringLiteral("maxLength:")));
    QVERIFY(!reference.contains(QStringLiteral("Group: Timestamp")));

    const auto capture = qEnvironmentVariable("TERMASTER_HELP_CAPTURE");
    if (!capture.isEmpty())
    {
        const auto path = capture.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive) ?
                              capture :
                              QDir(capture).filePath(QStringLiteral("HelpBrowser.png"));
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        browser.resize(1100, 760);
        browser.show();
        QApplication::processEvents();
        QVERIFY(browser.grab().save(path));
    }
}

void HelpBrowserTests::groupedSingleClickNavigation()
{
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
    browser.resize(1250, 800);
    browser.show();
    auto* tree = browser.findChild<QTreeWidget*>("helpContents");
    QVERIFY(tree);
    QTRY_VERIFY_WITH_TIMEOUT(tree->topLevelItemCount() == 5, 10000);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Getting started"));
    QCOMPARE(tree->topLevelItem(4)->text(0), QStringLiteral("Reference"));
    QVERIFY(browser.openTopic("index"));
    tree->expandAll();
    QTreeWidgetItem*        target = nullptr;
    QTreeWidgetItemIterator it(tree);
    while (*it)
    {
        const auto url = (*it)->data(0, Qt::UserRole).toUrl();
        if (url.isValid() && !url.isEmpty() && url != reader(browser)->source())
        {
            target = *it;
            break;
        }
        ++it;
    }
    QVERIFY(target);
    const auto expected = target->data(0, Qt::UserRole).toUrl();
    tree->scrollToItem(target);
    QApplication::processEvents();
    QSignalSpy changed(reader(browser), &QTextBrowser::sourceChanged);
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualItemRect(target).center());
    QCOMPARE(reader(browser)->source(), expected);
    QCOMPARE(changed.size(), 1);
    QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualItemRect(target).center());
    QCOMPARE(changed.size(), 1);
    reader(browser)->backward();
    QCOMPARE(browser.currentTopic(), QStringLiteral("index"));
}

void HelpBrowserTests::isolatedNativePreview()
{
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
    const auto ns = QHelpEngine::namespaceName(mainDocumentation());
    QUrl       index;
    index.setScheme("qthelp");
    index.setHost(ns);
    index.setPath("/doc/navigation.json");
    const auto envelope = QJsonDocument::fromJson(browser.engine().fileData(index)).object();
    const auto topics   = envelope.value("content").toObject().value("topics").toArray();
    QString    previewId;
    for (const auto& entry : topics)
    {
        const auto topic = entry.toObject();
        if (!topic.value("preview").toObject().isEmpty())
        {
            previewId = topic.value("id").toString();
            break;
        }
    }
    QVERIFY(!previewId.isEmpty());
    QVERIFY(browser.openTopic(previewId));
    auto* inspector = browser.findChild<QWidget*>("helpInspector");
    QVERIFY(inspector);
    QVERIFY(!inspector->isHidden());
    auto* form = browser.findChild<SettingsFormWidget*>("helpLivePreview");
    QVERIFY(form);
    auto* model = browser.findChild<SettingsFormModel*>();
    QVERIFY(model);
    const auto fields = model->schema().fields();
    QVERIFY(!fields.isEmpty());
    model->setValue(fields.first().key, QStringLiteral("local preview edit"));
    // The preview is a draft backed exclusively by its private owner.
    QVERIFY(model->isDirty());
    auto* toggle = browser.findChild<QToolButton*>("helpToggleExample");
    QVERIFY(toggle);
    toggle->click();
    QVERIFY(inspector->isHidden());
    toggle->click();
    QVERIFY(!inspector->isHidden());
    QCOMPARE(browser.findChild<SettingsFormWidget*>("helpLivePreview"), form);
    QVERIFY(model->isDirty());
    const auto collection = QFileInfo(browser.engine().collectionFile()).absolutePath();
    QVERIFY(!QFileInfo::exists(QDir(collection).filePath("preview-unused.yaml")));
    QVERIFY(browser.removeDocumentation(ns));
    QVERIFY(!browser.findChild<SettingsFormWidget*>("helpLivePreview"));
    QVERIFY(inspector->isHidden());
}

void HelpBrowserTests::allBuiltinPreviews()
{
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
    QUrl index;
    index.setScheme("qthelp");
    index.setHost(QHelpEngine::namespaceName(mainDocumentation()));
    index.setPath("/doc/navigation.json");
    const auto                   topics = QJsonDocument::fromJson(browser.engine().fileData(index))
                                              .object()
                                              .value("content")
                                              .toObject()
                                              .value("topics")
                                              .toArray();
    const QSet<QString>          expected {"widget.boolCheckBox",
                                           "widget.stringLineEdit",
                                           "widget.password",
                                           "widget.multiline",
                                           "widget.integer",
                                           "widget.integerTags",
                                           "widget.hexInteger",
                                           "widget.number",
                                           "widget.enumCombo",
                                           "widget.fontFamily",
                                           "widget.color",
                                           "widget.filePath",
                                           "widget.directoryPath",
                                           "widget.yaml",
                                           "widget.terminalPreview",
                                           "widget.timestampPreview"};
    QSet<QString>                visited;
    QPointer<SettingsFormWidget> previousForm;
    QPointer<SettingsFormModel>  previousModel;
    for (const auto& entry : topics)
    {
        const auto topic = entry.toObject();
        const auto id    = topic.value("id").toString();
        if (!expected.contains(id))
        {
            continue;
        }
        QVERIFY2(browser.openTopic(id), qPrintable(id));
        QVERIFY(previousForm.isNull());
        QVERIFY(previousModel.isNull());
        auto* form  = browser.findChild<SettingsFormWidget*>("helpLivePreview");
        auto* model = browser.findChild<SettingsFormModel*>();
        QVERIFY2(form, qPrintable(id));
        QVERIFY2(model, qPrintable(id));
        QVERIFY2(model->isValid(), qPrintable(id));
        QVERIFY2(model->errors().isEmpty(), qPrintable(id));
        QVERIFY(!model->isDirty());
        const auto preview = topic.value("preview").toObject();
        QCOMPARE(browser.findChild<QPlainTextEdit*>("helpExample")->toPlainText(), preview.value("code").toString());
        if (id == "widget.filePath")
        {
            auto* tabs = browser.findChild<QTabBar*>("helpLanguages");
            QVERIFY(tabs);
            QCOMPARE(tabs->count(), 2);
            tabs->setCurrentIndex(1);
            QCOMPARE(tabs->tabText(1), QString("YAML"));
            auto* code = browser.findChild<QPlainTextEdit*>("helpExample");
            QVERIFY(code->toPlainText().contains("termaster.settings-schema"));
            QCOMPARE(browser.findChild<SettingsFormWidget*>("helpLivePreview"), form);
            tabs->setCurrentIndex(0);
            QCOMPARE(code->toPlainText(), preview.value("code").toString());
        }
        const auto values = preview.value("values").toObject();
        for (const auto& field : model->schema().fields())
        {
            QVERIFY2(form->editor(field.key), qPrintable(id + ':' + field.key));
            if (values.contains(field.key))
            {
                QCOMPARE(model->value(field.key), values.value(field.key).toVariant());
            }
        }
        if (!model->schema().widget().isEmpty())
        {
            QVERIFY(form->findChildren<SettingsFieldEditor*>().size() > model->schema().fields().size());
        }
        const auto fields = model->schema().fields();
        QVERIFY(!fields.isEmpty());
        const auto key      = fields.first().key;
        const auto original = model->value(key);
        model->setValue(key, QVariantList {QStringLiteral("invalid scalar fixture")});
        QVERIFY2(!model->isValid(), qPrintable(id));
        QVERIFY2(!model->errors().isEmpty(), qPrintable(id));
        model->setValue(key, original);
        QVERIFY2(model->isValid(), qPrintable(id));
        QVERIFY(model->errors().isEmpty());
        previousForm  = form;
        previousModel = model;
        visited.insert(id);
    }
    QCOMPARE(visited, expected);
    QVERIFY(browser.openTopic("developer.widgets"));
    QVERIFY(previousForm.isNull());
    QVERIFY(previousModel.isNull());
    QVERIFY(browser.findChild<QWidget*>("helpInspector")->isHidden());
}

void HelpBrowserTests::captureReferencePages()
{
    const auto capture = qEnvironmentVariable("TERMASTER_HELP_CAPTURE");
    if (capture.isEmpty())
    {
        QSKIP("Set TERMASTER_HELP_CAPTURE to write native reference screenshots");
    }
    const QDir directory(capture.endsWith(".png", Qt::CaseInsensitive) ? QFileInfo(capture).absolutePath() : capture);
    QVERIFY(QDir().mkpath(directory.absolutePath()));
    const auto original = QApplication::palette();
    const auto restore  = qScopeGuard([&] { QApplication::setPalette(original); });
    if (qEnvironmentVariableIsSet("TERMASTER_HELP_DARK"))
    {
        auto palette = original;
        for (auto role : {QPalette::Base, QPalette::Window, QPalette::Button, QPalette::AlternateBase})
        {
            palette.setColor(role, QColor("#24282e"));
        }
        for (auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText})
        {
            palette.setColor(role, QColor("#eeeeee"));
        }
        palette.setColor(QPalette::Link, QColor("#8bc5ed"));
        palette.setColor(QPalette::LinkVisited, QColor("#d7ace8"));
        palette.setColor(QPalette::Accent, QColor("#e6bc76"));
        palette.setColor(QPalette::PlaceholderText, QColor("#b1b8c0"));
        palette.setColor(QPalette::AlternateBase, QColor("#323943"));
        palette.setColor(QPalette::Button, QColor("#404854"));
        QApplication::setPalette(palette);
    }
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
#ifdef HELP_PYTHON_QCH
    if (QFileInfo::exists(QString::fromUtf8(HELP_PYTHON_QCH)))
    {
        QVERIFY(browser.addDocumentation(QString::fromUtf8(HELP_PYTHON_QCH)));
    }
#endif
    browser.resize(qEnvironmentVariableIsSet("TERMASTER_HELP_NARROW") ? 750 : 1440, 900);
    browser.show();
    const QStringList pages {"processor.native.base64-codec",
                             "processor.native.timestamp",
                             "processor.native.bypass",
                             "developer.nodesdk",
                             "processing.lineflow",
                             "processing.codeflow.authoring",
                             "developer.widgets",
                             "widget.hexInteger",
                             "widget.integerTags",
                             "widget.filePath",
                             "widget.terminalPreview",
                             "processing.codeflow.properties",
                             "processing.codeflow",
                             "processing.codeflow.quickstart"};
    for (const auto& id : pages)
    {
        if (browser.engine().documentsForIdentifier(id).isEmpty())
        {
            continue;
        }
        QVERIFY(browser.openTopic(id));
        if (id == "processor.native.base64-codec")
        {
            auto*      list    = browser.findChild<QTreeWidget*>("helpNodeParameters");
            const auto matches = list->findItems("Line length", Qt::MatchRecursive | Qt::MatchExactly);
            QVERIFY(!matches.isEmpty());
            list->setCurrentItem(matches.first());
        }
        if (id == "processing.codeflow.quickstart")
        {
            reader(browser)->moveCursor(QTextCursor::End);
            reader(browser)->ensureCursorVisible();
        }
        QApplication::processEvents();
        QTest::qWait(150);
        auto filename = id;
        filename.replace('.', '-');
        QVERIFY(browser.grab().save(directory.filePath(filename + ".png")));
    }
}

void HelpBrowserTests::imagesFitArticleWidth()
{
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
    const auto ns     = QHelpEngine::namespaceName(mainDocumentation());
    const auto images = browser.engine().files(ns, QStringList {}, "png");
    QVERIFY(!images.isEmpty());
    browser.resize(1100, 760);
    browser.show();
    browser.openGenerated("image-fit", "Image", QString("![Reference](%1)").arg(images.first().toString()));
    auto* text       = reader(browser);
    auto  imageWidth = [text] {
        for (auto block = text->document()->begin(); block.isValid(); block = block.next())
        {
            for (auto it = block.begin(); !it.atEnd(); ++it)
            {
                const auto fragment = it.fragment();
                if (fragment.charFormat().isImageFormat())
                {
                    return fragment.charFormat().toImageFormat().width();
                }
            }
        }
        return -1.0;
    };
    QApplication::processEvents();
    QVERIFY(imageWidth() > 0);
    for (auto block = text->document()->begin(); block.isValid(); block = block.next())
    {
        if (block.text() == QString(QChar::ObjectReplacementCharacter))
        {
            QCOMPARE(block.blockFormat().lineHeightType(), int(QTextBlockFormat::SingleHeight));
        }
    }
    QVERIFY(imageWidth() <= text->viewport()->width() - 2 * text->document()->documentMargin());
    const auto original = imageWidth();
    browser.resize(680, 760);
    QApplication::processEvents();
    QVERIFY(imageWidth() <= original);
    QVERIFY(imageWidth() <= text->viewport()->width() - 2 * text->document()->documentMargin());
}

void HelpBrowserTests::nodeCatalogCoverage()
{
    QFile fixture(QFINDTESTDATA("NodeBaseline.json"));
    QVERIFY(fixture.open(QIODevice::ReadOnly));
    auto baseline = QJsonDocument::fromJson(fixture.readAll()).object();
    QCOMPARE(baseline.size(), 28);
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
    QUrl       index("qthelp://" + QHelpEngine::namespaceName(mainDocumentation()) + "/doc/navigation.json");
    const auto topics = QJsonDocument::fromJson(browser.engine().fileData(index))
                            .object()
                            .value("content")
                            .toObject()
                            .value("topics")
                            .toArray();
    for (const auto& item : topics)
    {
        const auto topic = item.toObject();
        if (!topic.value("id").toString().startsWith("processor.native."))
        {
            continue;
        }
        const auto node = QJsonDocument::fromJson(
                              browser.engine().fileData(index.resolved(QUrl(topic.value("nodeFile").toString()))))
                              .object();
        const auto id   = node.value("id").toString();
        QVERIFY2(baseline.contains(id), qPrintable(id));
        QVERIFY2(!node.value("description").toString().isEmpty(), qPrintable(id));
        QVERIFY2(node.value("body").toString().contains("## Example"), qPrintable(id));
        QVERIFY2(!node.contains("documentationError"), qPrintable(id));
        QJsonArray fields;
        for (const auto& value : node.value("fields").toArray())
        {
            const auto field = value.toObject();
            QVERIFY2(!field.value("description").toString().isEmpty(),
                     qPrintable(id + "." + field.value("key").toString()));
            fields.append(
                QJsonArray {field.value("key"), field.value("path"), field.value("type"), field.value("default")});
        }
        const QJsonArray actual {node.value("inputs"), node.value("outputs"), fields};
        QCOMPARE(actual, baseline.take(id).toArray());
        for (const auto& related : node.value("related").toArray())
        {
            QVERIFY2(!browser.engine().documentsForIdentifier("processor." + related.toString()).isEmpty(),
                     qPrintable(id));
        }
    }
    QVERIFY(baseline.isEmpty());
}

void HelpBrowserTests::authoredNodeSections()
{
    QString    diagnostic;
    const auto parts = NodeDocumentation::
        sections("## Usage\n\nIntro\n\n~~~text\n{{node.inputs}}\n~~~\n\n## Example\n\n{{node.outputs}}", &diagnostic);
    QVERIFY(diagnostic.isEmpty());
    QStringList kinds;
    for (const auto& section : parts)
    {
        kinds.append(section.toObject().value("kind").toString());
    }
    QCOMPARE(kinds, QStringList({"diagram", "markdown", "parameters", "markdown", "outputs", "related"}));
    NodeDocumentation::sections("{{node.inputs}}\n\n{{node.inputs}}", &diagnostic);
    QVERIFY(!diagnostic.isEmpty());

    QJsonObject content {
        {   "body", "## Usage\n\n**Example body**\n\n{{node.configuration}}\n\n{{node.inputs}}\n\n{{node.outputs}}"},
        { "fields",                                             QJsonObject {{"prefix", "**Long property notes**"}}},
        { "assets",                                                                                  QJsonObject {}},
        {"related",                                     QJsonArray {"example.prefix", "native.gate", "native.gate"}}
    };
    QJsonObject record {
        {       "type", "termaster.node-documentation"},
        {    "version",                              1},
        {"description",           "Node documentation"},
        {    "content",                        content}
    };
    QJsonObject node {
        {     "id",                                                        "example.prefix"                   },
        {  "title",                                                                                   "Prefix"},
        { "inputs",                                                                    QJsonArray {"incoming"}},
        {"outputs",                                                                    QJsonArray {"outgoing"}},
        { "fields",
         QJsonArray {
         QJsonObject {{"title", "Prefix"}, {"key", "prefix"}, {"active", true}, {"yaml", "prefix: test"}}}    }
    };
    NodeDocumentation::attach(node, record);
    QCOMPARE(node.value("related").toArray().size(), 1);
    HelpBrowser browser;
    browser.resize(750, 680);
    browser.show();
    browser.openGenerated("inline.test", "Prefix", "", node);
    auto* details = browser.findChild<QTextBrowser*>("helpNodeDetails");
    QVERIFY(details->toPlainText().contains("Long property notes"));
    QString prose;
    for (auto* section : browser.findChildren<QTextBrowser*>("helpNodeProse"))
    {
        prose += section->toPlainText();
    }
    QVERIFY(prose.contains("Example body"));
    QVERIFY(prose.contains("prefix: test"));
    QVERIFY(prose.contains("incoming"));
    QVERIFY(prose.contains("outgoing"));
    content.insert("assets",
                   QJsonObject {
                       {"../img.png", "invalid"}
    });
    record.insert("content", content);
    NodeDocumentation::attach(node, record);
    QVERIFY(node.contains("documentationError"));
    content.insert("assets", QJsonObject {});
    content.insert("fields",
                   QJsonObject {
                       {"unknown", "notes"}
    });
    record.insert("content", content);
    node.remove("documentationError");
    NodeDocumentation::attach(node, record);
    QVERIFY(node.contains("documentationError"));
}

void HelpBrowserTests::nodeReference()
{
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
    browser.resize(1040, 740);
    browser.show();
    auto* block   = browser.findChild<QWidget*>("helpNodeBlock");
    auto* list    = browser.findChild<QTreeWidget*>("helpNodeParameters");
    auto* details = browser.findChild<QTextBrowser*>("helpNodeDetails");
    QVERIFY(block && list && details);
    auto*      contents = browser.findChild<QTreeWidget*>("helpContents");
    const auto roots    = contents->findItems("Processor parameter reference", Qt::MatchRecursive | Qt::MatchExactly);
    QVERIFY(!roots.isEmpty());
    auto* root = roots.first();
    QVERIFY(root->childCount() > 0);
    for (int i = 0; i < root->childCount(); ++i)
    {
        auto* item = root->child(i);
        contents->setCurrentItem(item);
        if (!browser.currentTopic().startsWith("processor.native."))
        {
            continue;
        }
        QVERIFY2(block->isVisible(), qPrintable(item->text(0)));
        QVERIFY2(!details->toPlainText().isEmpty(), qPrintable(item->text(0)));
    }
    QVERIFY(browser.openTopic("processor.native.base64-codec"));
    QVERIFY(block->isVisible());
    QVERIFY(block->accessibleDescription().contains("Base64, Bytes"));
    QCOMPARE(list->topLevelItemCount(), 3);
    QCOMPARE(list->topLevelItem(0)->text(0), QString("Format"));
    QCOMPARE(list->topLevelItem(0)->child(0)->text(1), QString("Standard"));
    QVERIFY(!details->toPlainText().contains("tag:yaml"));
    auto* find = browser.findChild<QLineEdit*>("helpFind");
    find->setText("encodeLineLength");
    QTest::keyClick(find, Qt::Key_Return);
    QCOMPARE(list->currentItem()->text(0), QString("Line length"));
    QVERIFY(details->toPlainText().contains("4096"));
    QVERIFY(details->toPlainText().contains("encodeLineLength: 0"));
    list->setCurrentItem(list->topLevelItem(1)->child(0));
    QVERIFY(details->toPlainText().contains("decodeIgnoreWhitespace"));
    QVERIFY(browser.openTopic("index"));
    QVERIFY(!block->isVisible());
    reader(browser)->backward();
    QVERIFY(block->isVisible());
}

void HelpBrowserTests::nativeFullTextSearch()
{
    HelpBrowser browser;
    auto*       search = browser.engine().searchEngine();
    QSignalSpy  indexed(search, &QHelpSearchEngine::indexingFinished);
    QVERIFY(browser.addDocumentation(mainDocumentation()));
    // Registration schedules the native writer. An explicit simultaneous reindex cancels it
    // and can emit indexingFinished for the cancelled pass before the replacement has finished.
    QTRY_VERIFY_WITH_TIMEOUT(!indexed.isEmpty(), 10000);

    browser.resize(1000, 700);
    browser.show();
    auto* navigation = browser.findChild<QTabWidget*>(QStringLiteral("helpNavigation"));
    QVERIFY(navigation);
    auto* toggle = browser.findChild<QToolButton*>("helpToggleContents");
    QVERIFY(toggle);
    toggle->click();
    QVERIFY(navigation->isHidden());
    auto* input = search->queryWidget()->findChild<QLineEdit*>();
    QVERIFY(input);

    QSignalSpy completed(search, &QHelpSearchEngine::searchingFinished);
    QTest::keyClicks(input, QStringLiteral("workspace"));
    QTest::keyClick(input, Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(!completed.isEmpty(), 10000);
    QVERIFY(!navigation->isHidden());
    QCOMPARE(navigation->currentIndex(), 1);
    QCOMPARE(search->searchInput(), QStringLiteral("workspace"));
    QVERIFY(search->searchResultCount() > 0);
    const auto results = search->searchResults(0, search->searchResultCount());
    QVERIFY(!results.isEmpty());
    for (const auto& result : results)
    {
        QCOMPARE(result.url().scheme(), QStringLiteral("qthelp"));
        QCOMPARE(result.url().host(), QHelpEngine::namespaceName(mainDocumentation()));
    }

    completed.clear();
    input->selectAll();
    QTest::keyClicks(input, QStringLiteral("UnmatchedTermA849D34F0C1240D9"));
    QTest::keyClick(input, Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(!completed.isEmpty(), 10000);
    QCOMPARE(search->searchResultCount(), 0);
}

void HelpBrowserTests::findAndHistory()
{
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(mainDocumentation()));
    browser.resize(1000, 700);
    browser.show();
    QVERIFY(browser.openTopic(QStringLiteral("index")));
    QVERIFY(browser.openTopic(QStringLiteral("workspace")));
    auto* back    = browser.findChild<QToolButton*>(QStringLiteral("helpBack"));
    auto* forward = browser.findChild<QToolButton*>(QStringLiteral("helpForward"));
    auto* find    = browser.findChild<QLineEdit*>(QStringLiteral("helpFind"));
    auto* text    = reader(browser);
    QVERIFY(back);
    QVERIFY(forward);
    QVERIFY(find);
    QVERIFY(text);
    QVERIFY(back->isEnabled());
    QTest::mouseClick(back, Qt::LeftButton);
    QCOMPARE(browser.currentTopic(), QStringLiteral("index"));
    QVERIFY(forward->isEnabled());
    QTest::mouseClick(forward, Qt::LeftButton);
    QCOMPARE(browser.currentTopic(), QStringLiteral("workspace"));

    find->setText(QStringLiteral("session"));
    QTest::keyClick(find, Qt::Key_Return);
    QCOMPARE(text->textCursor().selectedText().toLower(), QStringLiteral("session"));

    browser.openGenerated(QStringLiteral("generated.test"),
                          QStringLiteral("Generated"),
                          QStringLiteral("Initial value"));
    QVERIFY(text->toPlainText().contains(QStringLiteral("Initial value")));
    browser.openGenerated(QStringLiteral("generated.test"),
                          QStringLiteral("Generated"),
                          QStringLiteral("Updated value"));
    QVERIFY(text->toPlainText().contains(QStringLiteral("Updated value")));
    QVERIFY(!text->toPlainText().contains(QStringLiteral("Initial value")));
}

void HelpBrowserTests::disabledPluginDocumentationAndRemoval()
{
    // Loading only the compiled bundle exercises discovery without a plugin host or DLL startup.
    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(pluginDocumentation()));
    const auto namespaceName = QHelpEngine::namespaceName(pluginDocumentation());
    QVERIFY(browser.namespaces().contains(namespaceName));
    QVERIFY(browser.openTopic(QStringLiteral("example.prefix")));
    auto* text = reader(browser);
    QVERIFY(text);
    QVERIFY(text->toPlainText().contains(QStringLiteral("sample.prefix")));
    QVERIFY(text->toPlainText().contains(QStringLiteral("Parameters")));
    QVERIFY(text->toPlainText().contains(QStringLiteral("maxLength:")));
    QVERIFY(text->toPlainText().contains(QStringLiteral("256")));
    QVERIFY(text->toPlainText().contains(QStringLiteral("[sample]")));
    const auto copiedPage = text->toPlainText();

    QString error;
    QVERIFY2(browser.removeDocumentation(namespaceName, &error), qPrintable(error));
    QVERIFY(error.isEmpty());
    QVERIFY(!browser.namespaces().contains(namespaceName));
    QVERIFY(browser.engine().documentsForIdentifier(QStringLiteral("example.prefix")).isEmpty());
    QCOMPARE(text->toPlainText(), copiedPage);
    auto* status = browser.findChild<QLabel*>(QStringLiteral("helpStatus"));
    QVERIFY(status);
    QVERIFY(status->text().contains(QStringLiteral("retained copy")));
    QVERIFY(!text->isBackwardAvailable());
    QVERIFY(!text->isForwardAvailable());
    QVERIFY(!browser.openTopic(QStringLiteral("example.prefix")));
    QVERIFY(text->toPlainText().contains(QStringLiteral("unavailable")));
}

void HelpBrowserTests::ownedCompiledSnapshots()
{
    QTemporaryDir sourceDirectory;
    QVERIFY(sourceDirectory.isValid());
    const auto pluginOriginal = sourceDirectory.filePath(QStringLiteral("Plugin.qch"));
    const auto mainOriginal   = sourceDirectory.filePath(QStringLiteral("Main.qch"));
    QVERIFY(QFile::copy(pluginDocumentation(), pluginOriginal));
    QVERIFY(QFile::copy(mainDocumentation(), mainOriginal));

    HelpBrowser browser;
    QVERIFY(browser.addDocumentation(pluginOriginal));
    QVERIFY(browser.addDocumentation(pluginOriginal));
    QVERIFY(browser.addDocumentation(mainOriginal));
    const auto pluginNamespace     = QHelpEngine::namespaceName(pluginOriginal);
    const auto mainNamespace       = QHelpEngine::namespaceName(mainOriginal);
    const auto pluginSnapshot      = browser.engine().documentationFileName(pluginNamespace);
    const auto mainSnapshot        = browser.engine().documentationFileName(mainNamespace);
    const auto collectionDirectory = QFileInfo(browser.engine().collectionFile()).absolutePath();
    QCOMPARE(QFileInfo(pluginSnapshot).absolutePath(), collectionDirectory);
    QCOMPARE(QFileInfo(mainSnapshot).absolutePath(), collectionDirectory);
    QVERIFY(QFileInfo(pluginSnapshot).canonicalFilePath() != QFileInfo(pluginOriginal).canonicalFilePath());
    QVERIFY(QFileInfo(mainSnapshot).canonicalFilePath() != QFileInfo(mainOriginal).canonicalFilePath());

    // No SQLite reader may keep a provider's distribution file open.
    QVERIFY(QFile::remove(pluginOriginal));
    QVERIFY(QFile::remove(mainOriginal));
    QVERIFY(browser.openTopic(QStringLiteral("index")));
    QVERIFY(reader(browser)->toPlainText().contains(QStringLiteral("Termaster reference")));
    const auto images = browser.engine().files(mainNamespace, QStringList {}, QStringLiteral("png"));
    QVERIFY(!images.isEmpty());
    const auto image = browser.engine().fileData(images.first());
    QVERIFY(image.startsWith(QByteArray::fromHex("89504e470d0a1a0a")));
    QCOMPARE(reader(browser)->loadResource(QTextDocument::ImageResource, images.first()).toByteArray(), image);

    QVERIFY(browser.openTopic(QStringLiteral("example.prefix")));
    const auto retained = reader(browser)->toPlainText();
    QVERIFY(retained.contains(QStringLiteral("sample.prefix")));
    QVERIFY(browser.removeDocumentation(pluginNamespace));
    QCOMPARE(reader(browser)->toPlainText(), retained);
    auto* status = browser.findChild<QLabel*>(QStringLiteral("helpStatus"));
    QVERIFY(status);
    QVERIFY(status->text().contains(QStringLiteral("retained copy")));
    QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(pluginSnapshot), 10000);
    QVERIFY(QFileInfo::exists(mainSnapshot));
}

void HelpBrowserTests::missingTopicsAndInvalidDocumentation()
{
    HelpBrowser browser;
    QString     error;
    QVERIFY(!browser.addDocumentation(QStringLiteral("relative.qch"), &error));
    QVERIFY(!error.isEmpty());
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile invalid(directory.filePath(QStringLiteral("invalid.qch")));
    QVERIFY(invalid.open(QIODevice::WriteOnly));
    QCOMPARE(invalid.write("not a compiled help database"), qint64(28));
    invalid.close();
    QVERIFY(!browser.addDocumentation(invalid.fileName(), &error));
    QVERIFY(!error.isEmpty());
    QFile oversized(directory.filePath(QStringLiteral("oversized.qch")));
    QVERIFY(oversized.open(QIODevice::WriteOnly));
    QVERIFY(oversized.resize(64 * 1024 * 1024 + 1));
    oversized.close();
    QVERIFY(!browser.addDocumentation(oversized.fileName(), &error));
    QVERIFY(error.contains(QStringLiteral("64 MiB")));
    QVERIFY(browser.addDocumentation(mainDocumentation(), &error));
    QVERIFY(error.isEmpty());
    QVERIFY(browser.addDocumentation(mainDocumentation(), &error));
    QVERIFY(error.isEmpty());
    QVERIFY(!browser.removeDocumentation(QStringLiteral("unknown.namespace"), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!browser.openTopic(QStringLiteral("topic.does.not.exist")));
    QCOMPARE(browser.currentTopic(), QStringLiteral("topic.does.not.exist"));
    QVERIFY(reader(browser)->toPlainText().contains(QStringLiteral("unavailable")));
}

void HelpBrowserTests::blocksUnsafeResourcesAndRequiresExplicitExternalClick()
{
    HelpBrowser browser;
    browser.resize(1000, 700);
    browser.show();
    QSignalSpy external(&browser, &HelpBrowser::externalLinkRequested);
    const QUrl website(QStringLiteral("https://example.invalid/help"));
    browser.openGenerated(QStringLiteral("links"),
                          QStringLiteral("Links"),
                          QStringLiteral("[External website](https://example.invalid/help)\n\n"
                                         "![Blocked remote image](https://example.invalid/image.png)"));
    auto* text = reader(browser);
    QVERIFY(text);
    QApplication::processEvents();
    QCOMPARE(external.size(), 0);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile privateFile(directory.filePath(QStringLiteral("private.txt")));
    QVERIFY(privateFile.open(QIODevice::WriteOnly));
    QVERIFY(privateFile.write("private fixture content") > 0);
    privateFile.close();
    const auto local  = QUrl::fromLocalFile(privateFile.fileName());
    const auto source = text->source();
    for (const auto& url :
         {local, website, QUrl(QStringLiteral("data:text/plain,private")), QUrl(QStringLiteral("javascript:alert(1)"))})
    {
        QVERIFY(text->loadResource(QTextDocument::HtmlResource, url).toByteArray().isEmpty());
        QVERIFY(text->loadResource(QTextDocument::ImageResource, url).toByteArray().isEmpty());
        text->setSource(url);
        QCOMPARE(text->source(), source);
    }
    QCOMPARE(external.size(), 0);
    QVERIFY(clickTextLink(*text, QStringLiteral("External website")));
    QTRY_COMPARE_WITH_TIMEOUT(external.size(), 1, 10000);
    QCOMPARE(external.first().first().toUrl(), website);
    QCOMPARE(text->source(), source);
}

void HelpBrowserTests::cancelsOwnedWorkersBeforeCollectionRemoval()
{
    for (int iteration = 0; iteration < 2; ++iteration)
    {
        QString       collection;
        QElapsedTimer elapsed;
        elapsed.start();
        {
            HelpBrowser browser;
            collection = browser.engine().collectionFile();
            QVERIFY(QFileInfo::exists(collection));
            QVERIFY(browser.addDocumentation(mainDocumentation()));
            browser.engine().searchEngine()->reindexDocumentation();
            browser.engine().searchEngine()->search(QStringLiteral("workspace"));
        }
        QVERIFY2(elapsed.elapsed() < 10000, "Help shutdown exceeded the bounded worker completion interval");
        QVERIFY(!QFileInfo::exists(collection));
        QVERIFY(!QFileInfo::exists(QFileInfo(collection).absolutePath()));
    }
}

QTEST_MAIN(HelpBrowserTests)
#include "HelpBrowserTests.moc"
