#include "../Processing/CodeflowFixture.h"
#include "Codeflow.h"
#include "Gui/Processing/SourceEditorDialog.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSpinBox>
#include <QSyntaxHighlighter>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextEdit>
#include <QTextLayout>
#include <QTimer>
#include <QToolButton>
#include <QtTest>
#include <Termaster/Core/Gui/Path/PathInput.h>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>
#include <Termaster/Core/Processing/NativeProcessors.h>
#include <stdexcept>

namespace
{
QVariantMap fixture(const QString& code = prefixProcessorSource(1))
{
    return {
        {    "id","fixture-codeflow"                  },
        {  "name",            "Unicode codec"},
        {  "kind",                 "codeflow"},
        {"source",
         QVariantMap {{"code", code},
         {"className", "Codeflow"},
         {"python", Codeflow::defaultPython()},
         {"startupTimeoutMs", 2500},
         {"timeoutMs", 1500},
         {"stopTimeoutMs", 100}}             }
    };
}
QPlainTextEdit* sourceEditor(SourceEditorDialog& dialog)
{
    if (auto* editor = dialog.findChild<QPlainTextEdit*>("sourceSource"))
    {
        return editor;
    }
    for (auto* editor : dialog.findChildren<QPlainTextEdit*>())
    {
        if (!editor->isReadOnly())
        {
            return editor;
        }
    }
    return nullptr;
}
QLineEdit* field(SourceEditorDialog& dialog, const QString& name, int index)
{
    if (auto* edit = dialog.findChild<QLineEdit*>(name))
    {
        return edit;
    }
    const auto edits = dialog.findChildren<QLineEdit*>();
    return edits.value(index);
}
QAction* action(SourceEditorDialog& dialog, const QString& title)
{
    for (auto* item : dialog.findChildren<QAction*>())
    {
        if (item->text().remove('&') == title)
        {
            return item;
        }
    }
    return nullptr;
}
bool diagnosticContains(SourceEditorDialog& dialog, const QString& text)
{
    for (auto* editor : dialog.findChildren<QTextEdit*>())
    {
        if (editor->toPlainText().contains(text, Qt::CaseInsensitive))
        {
            return true;
        }
    }
    for (auto* editor : dialog.findChildren<QPlainTextEdit*>())
    {
        if (editor->toPlainText().contains(text, Qt::CaseInsensitive))
        {
            return true;
        }
    }
    return false;
}
bool hasPython()
{
    return !Codeflow::defaultPython().isEmpty() && QFileInfo::exists(Codeflow::hostScript());
}
class FixtureHighlighter final : public QSyntaxHighlighter
{
public:
    explicit FixtureHighlighter(QTextDocument* document, std::shared_ptr<std::atomic_int> destroyed) :
        QSyntaxHighlighter(document), _destroyed(std::move(destroyed))
    {
    }
    ~FixtureHighlighter() override
    {
        ++*_destroyed;
    }

protected:
    void highlightBlock(const QString& text) override
    {
        if (text.startsWith("component"))
        {
            setFormat(0, 9, QColor(Qt::darkCyan));
        }
    }

private:
    std::shared_ptr<std::atomic_int> _destroyed;
};
} // namespace

class CodeflowEditorTests final : public QObject
{
    Q_OBJECT
private slots:
    void nonPythonProviderControlsCommonEditor()
    {
        ProcessorRegistry      registry;
        SettingsWidgetRegistry widgets;
        auto                   tools = std::make_shared<ProcessorCatalog::SourceTools>();
        tools->kind                  = "fixture.cpp";
        tools->title                 = "Component source";
        tools->inlineTitle           = "Component";
        tools->runtimeKey            = "compiler";
        tools->runtimeTitle          = "Build tool";
        tools->fileFilter            = "Components (*.component)";
        tools->defaultFile           = "Main.component";
        tools->defaultClass          = "FixtureComponent";
        tools->helpTopic             = "fixture.component";
        tools->lineComment           = "//";
        tools->indentAfter           = "{";
        tools->indentWidth           = 2;
        tools->executionModes        = {
            {"standalone", "Standalone", "Runs in a separate tool process."},
            {"hosted", "Hosted", "Runs inside the application; trusted code only.", false}
        };
        tools->defaultExecutionMode = "standalone";
        tools->defaultRuntime       = [] { return QString("fixture-toolchain"); };
        tools->templateSource       = [](int) { return QString("component Demo {\n}\n"); };
        auto highlighterDestroyed   = std::make_shared<std::atomic_int>(0);
        tools->highlighter          = [highlighterDestroyed](QTextDocument* document) {
            return new FixtureHighlighter(document, highlighterDestroyed);
        };
        auto inspected = std::make_shared<QVariantMap>();
        tools->inspect = [inspected](const QVariantMap& source, QString*, std::shared_ptr<std::atomic_bool>) {
            *inspected = source;
            if (source.value("code").toString().contains("fixture-failure"))
            {
                throw std::runtime_error("fixture descriptor exception");
            }
            return QVariantMap {
                {"className",                                source.value("className")                             },
                {   "inputs",   QVariantList {QVariantMap {{"id", "input"}, {"title", "Input"}, {"type", "bytes"}}}},
                {  "outputs", QVariantList {QVariantMap {{"id", "output"}, {"title", "Output"}, {"type", "bytes"}}}},
                {   "schema",
                 QVariantMap {{"type", "object"},
                 {"properties",
                 QVariantMap {{"width", QVariantMap {{"type", "integer"}, {"default", 3}}}}}}                      },
                { "defaults",                                                            QVariantMap {{"width", 3}}}
            };
        };
        tools->definition =
            [](const QString& id, const QString& name, const QVariantMap& source, const QVariantMap& description) {
                return QVariantMap {
                    {      "id",                            id},
                    {    "name",                          name},
                    {    "kind",                 "fixture.cpp"},
                    {  "source",                        source},
                    {"defaults", description.value("defaults")}
                };
            };
        QVariantMap        applied;
        SourceEditorDialog dialog({},
                                  tools,
                                  registry,
                                  widgets,
                                  [&](const QVariantMap&, const QVariantMap& candidate, QString*) {
                                      applied = candidate;
                                      return true;
                                  });
        dialog.setInlineMode(1);
        dialog.show();
        QCOMPARE(dialog.helpTopic(), QString("fixture.component"));
        QCOMPARE(field(dialog, "sourceRuntime", 2)->text(), QString("fixture-toolchain"));
        QCOMPARE(field(dialog, "sourceClass", 3)->text(), QString("FixtureComponent"));
        QVERIFY(inspected->isEmpty());
        auto* modes = dialog.findChild<QComboBox*>("sourceExecutionMode");
        QVERIFY(modes);
        QCOMPARE(modes->currentData().toString(), QString("standalone"));
        auto* inspector = dialog.findChild<QTabWidget*>("sourceInspector");
        QVERIFY(inspector);
        inspector->setCurrentIndex(2);
        QVERIFY(modes->isVisible());
        modes->setCurrentIndex(modes->findData("hosted"));
        QVERIFY(!dialog.findChild<QSpinBox*>("timeoutMs")->isEnabled());
        QCOMPARE(dialog.findChild<QLabel*>("sourceExecutionDescription")->text(),
                 QString("Runs inside the application; trusted code only."));
        inspector->setCurrentIndex(0);
        auto* findBar = dialog.findChild<QWidget*>("sourceFindBar");
        QVERIFY(findBar);
        QVERIFY(findBar->isHidden());
        auto* editor = sourceEditor(dialog);
        QVERIFY(editor);
        QCOMPARE(editor->toPlainText(), QString("component Demo {\n}\n"));
        QTest::qWait(30);
        QVERIFY(!editor->document()->firstBlock().layout()->formats().isEmpty());
        editor->setPlainText("component Demo {");
        auto cursor = editor->textCursor();
        cursor.movePosition(QTextCursor::End);
        editor->setTextCursor(cursor);
        editor->setFocus();
        QTest::keyClick(editor, Qt::Key_Return);
        QCOMPARE(editor->textCursor().block().text(), QString("  "));
        QTest::keyClick(editor, Qt::Key_Slash, Qt::ControlModifier);
        QVERIFY(editor->textCursor().block().text().startsWith("// "));
        action(dialog, "Save")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(!applied.isEmpty(), 3000);
        QCOMPARE(applied.value("kind").toString(), QString("fixture.cpp"));
        QCOMPARE(applied.value("defaults").toMap().value("width").toInt(), 3);
        QCOMPARE(inspected->value("compiler").toString(), QString("fixture-toolchain"));
        QCOMPARE(inspected->value("className").toString(), QString("FixtureComponent"));
        QCOMPARE(inspected->value("executionMode").toString(), QString("hosted"));
        QCOMPARE(applied.value("source").toMap().value("executionMode").toString(), QString("hosted"));
        SourceEditorDialog reopened(applied, tools, registry, widgets, {});
        QCOMPARE(reopened.findChild<QComboBox*>("sourceExecutionMode")->currentData().toString(), QString("hosted"));
        modes->setCurrentIndex(modes->findData("standalone"));
        QVERIFY(dialog.findChild<QSpinBox*>("timeoutMs")->isEnabled());
        action(dialog, "Apply")->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(applied.value("source").toMap().value("executionMode").toString(),
                                  QString("standalone"),
                                  3000);
        QVERIFY(!inspected->contains("python"));
        QVERIFY(!applied.value("source").toMap().contains("file"));
        editor->setPlainText("fixture-failure");
        action(dialog, "Check")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(diagnosticContains(dialog, "fixture descriptor exception"), 3000);
        QCOMPARE(dialog.definition(), applied);
        dialog.releaseEditors();
        QCOMPARE(highlighterDestroyed->load(), 1);
    }

    void inlineSaveAppliesWithoutFilesAndRetainsProperties()
    {
        if (!hasPython())
        {
            QSKIP("Python execution helper is unavailable");
        }
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        auto original = fixture();
        auto source   = original.value("source").toMap();
        source.insert("file", directory.filePath("must-not-write.py"));
        original.insert("source", source);
        original.insert("defaults",
                        QVariantMap {
                            {"prefix", "saved"}
        });
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        QVariantMap        applied;
        int                applications = 0;
        SourceEditorDialog dialog(original,
                                  registry.sourceTools("codeflow"),
                                  registry,
                                  widgets,
                                  [&](const QVariantMap&, const QVariantMap& candidate, QString*) {
                                      applied = candidate;
                                      ++applications;
                                      return true;
                                  });
        dialog.setInlineMode(1);
        dialog.setWorkspaceDirectory(directory.path());
        dialog.show();
        QVERIFY(field(dialog, "sourceFile", 1)->isHidden() || !field(dialog, "sourceFile", 1)->isVisible());
        QVERIFY(field(dialog, "sourceName", 0)->isReadOnly());
        QVERIFY(!action(dialog, "Restart")->isVisible());
        QSignalSpy stopped(&dialog, &SourceEditorDialog::stopRequested);
        action(dialog, "Stop")->trigger();
        QCOMPARE(stopped.size(), 0);
        action(dialog, "Check")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(dialog.findChild<SettingsFormModel*>(), 6000);
        auto* form = dialog.findChild<SettingsFormModel*>();
        QCOMPARE(form->value("prefix").toString(), QString("saved"));
        form->setValue("prefix", "inline draft");
        action(dialog, "Save")->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(applications, 1, 6000);
        QVERIFY(!applied.value("source").toMap().contains("file"));
        QCOMPARE(applied.value("defaults").toMap().value("prefix").toString(), QString("inline draft"));
        QCOMPARE(dialog.findChild<QLabel*>("sourceStatus")->text(), QString("Applied to diagram draft"));
        QVERIFY(QDir(directory.path()).entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
        QVERIFY(dialog.close());
    }

    void inlineApplyRejectsChangedInterface()
    {
        if (!hasPython())
        {
            QSKIP("Python execution helper is unavailable");
        }
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        bool               called = false;
        SourceEditorDialog dialog(fixture(Codeflow::templateSource(2)),
                                  registry.sourceTools("codeflow"),
                                  registry,
                                  widgets,
                                  [&](const QVariantMap&, const QVariantMap&, QString*) {
                                      called = true;
                                      return true;
                                  });
        dialog.setInlineMode(1);
        action(dialog, "Apply")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(diagnosticContains(dialog, "must remain 1 input"), 6000);
        QVERIFY(!called);
    }

    void closingMetadataOrPropertyDraftRequiresConfirmation()
    {
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        SourceEditorDialog dialog(fixture(), registry.sourceTools("codeflow"), registry, widgets, {});
        dialog.show();
        field(dialog, "sourceName", 0)->setText("Changed title");
        bool asked = false;
        QTimer::singleShot(0, &dialog, [&] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (box)
            {
                asked = true;
                box->done(QMessageBox::No);
            }
        });
        QVERIFY(!dialog.close());
        QVERIFY(asked);
        QVERIFY(dialog.isVisible());
        field(dialog, "sourceName", 0)->setText("Unicode codec");
        auto* timeout = dialog.findChild<QSpinBox*>("timeoutMs");
        QVERIFY(timeout);
        timeout->setValue(timeout->value() + 20);
        asked = false;
        QTimer::singleShot(0, &dialog, [&] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (box)
            {
                asked = true;
                box->done(QMessageBox::No);
            }
        });
        // Escape/reject must use the same guarded close path.
        dialog.reject();
        QVERIFY(asked);
        QVERIFY(dialog.isVisible());
        timeout->setValue(timeout->value() - 20);
        if (hasPython())
        {
            action(dialog, "Check")->trigger();
            QTRY_VERIFY_WITH_TIMEOUT(dialog.findChild<SettingsFormModel*>(), 6000);
            dialog.findChild<SettingsFormModel*>()->setValue("prefix", "draft");
            asked = false;
            QTimer::singleShot(0, &dialog, [&] {
                auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (box)
                {
                    asked = true;
                    box->done(QMessageBox::No);
                }
            });
            QVERIFY(!dialog.close());
            QVERIFY(asked);
        }
    }

    void publicationFailurePreservesBaselineAndCanBeRetried()
    {
        if (!hasPython())
        {
            QSKIP("Python execution helper is unavailable");
        }
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        const auto         original          = fixture();
        int                attempts          = 0;
        bool               baselineUnchanged = true;
        QVariantMap        published;
        SourceEditorDialog dialog(original,
                                  registry.sourceTools("codeflow"),
                                  registry,
                                  widgets,
                                  [&](const QVariantMap& baseline, const QVariantMap& candidate, QString* error) {
                                      baselineUnchanged = baselineUnchanged && baseline == original;
                                      ++attempts;
                                      if (attempts == 1)
                                      {
                                          *error = "fixture catalog conflict";
                                          return false;
                                      }
                                      published = candidate;
                                      return true;
                                  });
        dialog.setDefaultDirectory(directory.filePath("scripts"));
        dialog.setWorkspaceDirectory(directory.path());
        auto* apply = action(dialog, "Apply");
        QVERIFY(apply);
        apply->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(attempts, 1, 6000);
        const QString file = field(dialog, "sourceFile", 1)->text();
        QVERIFY(QFileInfo::exists(file));
        QCOMPARE(dialog.definition(), original);
        QVERIFY(diagnosticContains(dialog, "Source saved, but publication failed"));
        QVERIFY(dialog.findChild<QLabel*>("sourceStatus")->text().contains("Partial save"));
        apply->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(attempts, 2, 6000);
        QVERIFY(baselineUnchanged);
        QCOMPARE(dialog.definition(), published);
        const QString storedFile = published.value("source").toMap().value("file").toString();
        QVERIFY(QDir::isRelativePath(storedFile));
        QCOMPARE(QDir(directory.path()).absoluteFilePath(storedFile), file);
    }

    void workspaceRelativeSourceLoadsDiskRevisionAndDetectsRemoval()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QVERIFY(QDir(directory.path()).mkpath("scripts"));
        const QString    path = directory.filePath("scripts/main.py");
        const QByteArray disk = Codeflow::templateSource(1).toUtf8() + "\n# current disk revision\n";
        QFile            file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(disk), disk.size());
        file.close();
        auto definition = fixture("# cached approved revision\n");
        auto source     = definition.value("source").toMap();
        source.insert("file", "scripts/main.py");
        definition.insert("source", source);
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        SourceEditorDialog dialog(definition, registry.sourceTools("codeflow"), registry, widgets, {});
        dialog.setWorkspaceDirectory(directory.path());
        auto* editor = sourceEditor(dialog);
        QVERIFY(editor);
        QCOMPARE(editor->toPlainText().toUtf8(), disk);
        QVERIFY(dialog.findChild<QLabel*>("sourceStatus")->text().contains("differs"));
        editor->appendPlainText("# draft change");
        action(dialog, "Save")->trigger();
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), editor->toPlainText().toUtf8());
        file.close();
        QVERIFY(QFile::remove(path));
        action(dialog, "Save")->trigger();
        QVERIFY(!QFileInfo::exists(path));
        QVERIFY(diagnosticContains(dialog, "removed externally"));
        editor->document()->setModified(false);
    }

    void repeatedChecksRetainPropertyDraftAndUnknownDefaults()
    {
        if (!hasPython())
        {
            QSKIP("Python execution helper is unavailable");
        }
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        auto definition = fixture();
        definition.insert("defaults",
                          QVariantMap {
                              {        "prefix", "saved"},
                              {"future-setting",      42}
        });
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QVariantMap        published;
        SourceEditorDialog dialog(definition,
                                  registry.sourceTools("codeflow"),
                                  registry,
                                  widgets,
                                  [&](const QVariantMap&, const QVariantMap& candidate, QString*) {
                                      published = candidate;
                                      return true;
                                  });
        dialog.setDefaultDirectory(directory.path());
        dialog.setWorkspaceDirectory(directory.path());
        auto* check = action(dialog, "Check");
        QVERIFY(check);
        check->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(dialog.findChild<SettingsFormModel*>(), 6000);
        auto* first = dialog.findChild<SettingsFormModel*>();
        QCOMPARE(first->value("prefix").toString(), QString("saved"));
        first->setValue("prefix", "unsaved draft");
        QPointer<SettingsFormModel> old(first);
        check->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(old.isNull(), 6000);
        auto* refreshed = dialog.findChild<SettingsFormModel*>();
        QVERIFY(refreshed);
        QCOMPARE(refreshed->value("prefix").toString(), QString("unsaved draft"));
        // FormModel exposes recognized fields; publication must preserve unknown settings too.
        action(dialog, "Apply")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(!published.isEmpty(), 6000);
        QCOMPARE(published.value("defaults").toMap().value("future-setting").toInt(), 42);
        QCOMPARE(published.value("defaults").toMap().value("prefix").toString(), QString("unsaved draft"));
    }

    void openingDoesNotImportSource()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString          marker = directory.filePath("must-not-exist");
        const QString          code   = QString("from pathlib import Path\nPath(%1).write_text('imported')\n")
                                            .arg("r'" + marker + "'")
                                      + Codeflow::templateSource(1);
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        SourceEditorDialog dialog(fixture(code), registry.sourceTools("codeflow"), registry, widgets, {});
        dialog.show();
        QTest::qWait(80);
        QVERIFY(!QFileInfo::exists(marker));
        QVERIFY(sourceEditor(dialog));
        QVERIFY(!dialog.findChild<SettingsFormWidget*>());
    }

    void checkIsAsynchronousAndBuildsDeclaredPreview()
    {
        if (!hasPython())
        {
            QSKIP("Python execution helper is unavailable");
        }
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        SourceEditorDialog dialog(fixture("import time\ntime.sleep(0.7)\n" + prefixProcessorSource(1)),
                                  registry.sourceTools("codeflow"),
                                  registry,
                                  widgets,
                                  {});
        dialog.show();
        auto* check = action(dialog, "Check");
        QVERIFY(check);
        int    ticks = 0;
        QTimer timer;
        timer.setInterval(10);
        connect(&timer, &QTimer::timeout, &dialog, [&ticks] { ++ticks; });
        timer.start();
        QElapsedTimer elapsed;
        elapsed.start();
        check->trigger();
        QVERIFY2(elapsed.elapsed() < 200, "Check blocked the GUI thread");
        QTest::qWait(250);
        QVERIFY(ticks >= 5);
        QTRY_VERIFY_WITH_TIMEOUT(dialog.findChild<SettingsFormWidget*>(), 6000);
        auto* form = dialog.findChild<SettingsFormWidget*>();
        QVERIFY(form->visibleFields().contains("prefix"));
        QVERIFY(diagnosticContains(dialog, "incoming"));
        QVERIFY(diagnosticContains(dialog, "outgoing"));
    }

    void closeCancelsImportWithoutJoiningGuiThread()
    {
        if (!hasPython())
        {
            QSKIP("Python execution helper is unavailable");
        }
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        auto* dialog = new SourceEditorDialog(fixture("while True:\n    pass\n" + Codeflow::templateSource(1)),
                                              registry.sourceTools("codeflow"),
                                              registry,
                                              widgets,
                                              {});
        dialog->show();
        auto* check = action(*dialog, "Check");
        QVERIFY(check);
        check->trigger();
        QTest::qWait(100);
        QElapsedTimer elapsed;
        elapsed.start();
        QVERIFY(dialog->close());
        delete dialog;
        QVERIFY2(elapsed.elapsed() < 500, "Closing waited for the Python worker");
        // Allow the context-bound completion to arrive after destruction.
        QTest::qWait(350);
    }

    void commonPathInputsCancelWithoutChangingDraftOrDisk()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString    path = directory.filePath("untouched.py");
        const QByteArray original("# source must remain untouched\n");
        QFile            file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(original), original.size());
        file.close();

        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        Codeflow::registerProvider(registry);
        int        inspections = 0;
        auto       tools       = std::make_shared<ProcessorCatalog::SourceTools>(*registry.sourceTools("codeflow"));
        const auto inspect     = tools->inspect;
        tools->inspect         = [&inspections, inspect](const QVariantMap&                source,
                                                         QString*                          error,
                                                         std::shared_ptr<std::atomic_bool> cancelled) {
            ++inspections;
            return inspect(source, error, cancelled);
        };
        int                publications = 0;
        SourceEditorDialog dialog(fixture(),
                                  tools,
                                  registry,
                                  widgets,
                                  [&publications](const QVariantMap&, const QVariantMap&, QString*) {
                                      ++publications;
                                      return true;
                                  });
        dialog.setDefaultDirectory(directory.path());
        auto* editor = sourceEditor(dialog);
        QVERIFY(editor);
        editor->setPlainText("# retained draft\n");
        editor->document()->setModified(true);
        auto* sourceField  = field(dialog, "sourceFile", 1);
        auto* runtimeField = field(dialog, "sourceRuntime", 2);
        QVERIFY(sourceField);
        QVERIFY(runtimeField);
        auto* source  = qobject_cast<PathInput*>(sourceField->parentWidget());
        auto* runtime = qobject_cast<PathInput*>(runtimeField->parentWidget());
        QVERIFY(source);
        QVERIFY(runtime);
        source->setPath(path);
        const QString sourceBefore  = source->path();
        const QString runtimeBefore = runtime->path();
        const QString draft         = editor->toPlainText();
        dialog.show();

        const bool nativeDisabled = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
        for (auto* input : {source, runtime})
        {
            auto* button = input->findChild<QToolButton*>();
            QVERIFY(button);
            QVERIFY(button->text().isEmpty());
            QVERIFY(!button->icon().isNull());
            QVERIFY(!button->toolTip().isEmpty());
            QVERIFY(button->sizeHint().width() <= input->lineEdit()->sizeHint().height() * 2);
            bool   cancelled = false;
            QTimer cancel;
            connect(&cancel, &QTimer::timeout, &dialog, [&cancelled] {
                if (auto* picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))
                {
                    cancelled = true;
                    picker->reject();
                }
            });
            cancel.start(10);
            button->click();
            QTRY_VERIFY(cancelled);
            cancel.stop();
        }
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, nativeDisabled);
        bool   discardCancelled = false;
        QTimer discard;
        connect(&discard, &QTimer::timeout, &dialog, [&discardCancelled] {
            if (auto* question = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
            {
                discardCancelled = true;
                question->done(QMessageBox::No);
            }
        });
        discard.start(10);
        QVERIFY(QMetaObject::invokeMethod(source,
                                          "pathSelected",
                                          Qt::DirectConnection,
                                          Q_ARG(QString, directory.filePath("other.py"))));
        discard.stop();
        QVERIFY(discardCancelled);
        QCOMPARE(source->path(), sourceBefore);
        QCOMPARE(runtime->path(), runtimeBefore);
        QCOMPARE(editor->toPlainText(), draft);
        QVERIFY(editor->document()->isModified());
        QCOMPARE(publications, 0);
        QCOMPARE(inspections, 0);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
        editor->document()->setModified(false);
    }

    void sourceSavePreservesUtf8AndRejectsExternalConflict()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        SourceEditorDialog dialog(fixture(), registry.sourceTools("codeflow"), registry, widgets, {});
        dialog.setDefaultDirectory(directory.path());
        dialog.setWorkspaceDirectory(directory.path());
        auto* editor = sourceEditor(dialog);
        QVERIFY(editor);
        auto* fileField = field(dialog, "sourceFile", 1);
        QVERIFY(fileField);
        const QString path = directory.filePath("unicode.py");
        fileField->setText(path);
        const QString code = Codeflow::templateSource(1) + QString::fromUtf8("\n# Привет · 日本語 · λ\n");
        editor->setPlainText(code);
        auto* save = action(dialog, "Save");
        QVERIFY(save);
        save->trigger();
        QFile saved(path);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), code.toUtf8());
        saved.close();
        QVERIFY(saved.open(QIODevice::WriteOnly | QIODevice::Truncate));
        const QByteArray external("# external revision\n");
        QCOMPARE(saved.write(external), external.size());
        saved.close();
        editor->appendPlainText("# editor draft");
        save->trigger();
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), external);
        QVERIFY(diagnosticContains(dialog, "changed externally"));
        QVERIFY(editor->toPlainText().contains("editor draft"));
        editor->document()->setModified(false);
    }

    void localIndentationCommentAndMultilineHighlighting()
    {
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        SourceEditorDialog dialog(fixture(), registry.sourceTools("codeflow"), registry, widgets, {});
        dialog.show();
        auto* editor = sourceEditor(dialog);
        QVERIFY(editor);
        editor->setFocus();
        QTest::qWait(30);
        editor->setPlainText("(packet)");
        auto bracketCursor = editor->textCursor();
        bracketCursor.setPosition(1);
        editor->setTextCursor(bracketCursor);
        QCOMPARE(editor->extraSelections().size(), 2);
        editor->setPlainText("if True:");
        auto cursor = editor->textCursor();
        cursor.movePosition(QTextCursor::End);
        editor->setTextCursor(cursor);
        QTest::keyClick(editor, Qt::Key_Return);
        QCOMPARE(editor->toPlainText(), QString("if True:\n    "));
        QTest::keyClick(editor, Qt::Key_Tab);
        QCOMPARE(editor->textCursor().block().text(), QString("        "));
        QTest::keyClick(editor, Qt::Key_Backtab);
        QCOMPARE(editor->textCursor().block().text(), QString("    "));
        QTest::keyClick(editor, Qt::Key_Slash, Qt::ControlModifier);
        QVERIFY(editor->textCursor().block().text().contains('#'));
        editor->setPlainText("message = f\"\"\"first\nsecond {1 + 2}\nthird\"\"\"\n# comment\n");
        QTest::qWait(30);
        const QTextBlock multiline = editor->document()->findBlockByNumber(1);
        QVERIFY(multiline.isValid());
        QVERIFY(!multiline.layout()->formats().isEmpty());
        QVERIFY(multiline.userState() > 0);
        editor->document()->setModified(false);
    }

    void liveSyntaxPalette()
    {
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        SourceEditorDialog dialog(fixture(Codeflow::templateSource(2)),
                                  registry.sourceTools("codeflow"),
                                  registry,
                                  widgets,
                                  {});
        auto*              editor = sourceEditor(dialog);
        QVERIFY(editor);
        dialog.show();
        const auto original = QApplication::palette();
        const auto restore  = qScopeGuard([&] { QApplication::setPalette(original); });
        const auto source   = editor->toPlainText();
        for (auto color : {Qt::darkCyan, Qt::darkMagenta})
        {
            auto palette = original;
            palette.setColor(QPalette::Link, color);
            QApplication::setPalette(palette);
            const auto first = [&] {
                return editor->document()->firstBlock().layout()->formats().value(0).format.foreground().color();
            };
            QTRY_COMPARE(first(), QColor(color));
            QCOMPARE(editor->toPlainText(), source);
        }
    }

    void nativeCapture()
    {
        const QString destination = qEnvironmentVariable("TERMASTER_CODEFLOW_CAPTURE");
        if (destination.isEmpty())
        {
            QSKIP("Native screenshot capture is opt-in");
        }
        QVERIFY(QDir().mkpath(destination));
        SettingsWidgetRegistry widgets;
        ProcessorRegistry      registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        SourceEditorDialog dialog(fixture(), registry.sourceTools("codeflow"), registry, widgets, {});
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        if (hasPython())
        {
            action(dialog, "Check")->trigger();
            QTRY_VERIFY_WITH_TIMEOUT(dialog.findChild<SettingsFormWidget*>(), 6000);
        }
        QTest::qWait(150);
        const QString scale  = qEnvironmentVariable("QT_SCALE_FACTOR", "1");
        const QString suffix = scale == "2" ? "200" : "100";
        const QPixmap image  = dialog.grab();
        QVERIFY(!image.isNull());
        QVERIFY(image.save(QDir(destination).filePath("CodeflowEditor-" + suffix + ".png")));
        auto* inspector = dialog.findChild<QTabWidget*>("sourceInspector");
        QVERIFY(inspector);
        inspector->setCurrentIndex(2);
        QTest::qWait(100);
        QVERIFY(dialog.grab().save(QDir(destination).filePath("CodeflowEditor-Execution-" + suffix + ".png")));
        auto* mode = dialog.findChild<QComboBox*>("sourceExecutionMode");
        QVERIFY(mode);
        QVERIFY(mode->findData("embedded") >= 0);
        mode->setCurrentIndex(mode->findData("embedded"));
        QVERIFY(!dialog.findChild<QSpinBox*>("timeoutMs")->isEnabled());
        QTest::qWait(100);
        QVERIFY(dialog.grab().save(QDir(destination).filePath("CodeflowEditor-Embedded-" + suffix + ".png")));
    }
};
QTEST_MAIN(CodeflowEditorTests)
#include "CodeflowEditorTests.moc"
