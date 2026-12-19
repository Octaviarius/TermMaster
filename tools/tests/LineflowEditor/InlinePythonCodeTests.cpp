#include "../Processing/CodeflowFixture.h"
#include "Codeflow.h"
#include "Gui/Processing/LineflowCanvas.h"
#include "Gui/Processing/LineflowEditorDialog.h"
#include "Gui/Processing/SourceEditorDialog.h"
#include "Gui/Terminal/TerminalProcessingPanel.h"
#include "Terminal/ProcessingRouter.h"

#include <QAction>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScopeGuard>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextEdit>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <Termaster/Core/Gui/Settings/SettingsFieldEditor.h>
#include <Termaster/Core/Gui/Settings/SettingsFormModel.h>
#include <Termaster/Core/Processing/NativeProcessors.h>

namespace
{
QVariantMap definitions(int channels)
{
    return {
        {"root",
         QVariantMap {{"id", "root"},
                      {"name", "Inline fixture"},
                      {"kind", "lineflow"},
                      {"source", QVariantMap {{"channels", channels}, {"nodes", QVariantList {}}}}}}
    };
}
QAction* action(SourceEditorDialog& dialog, const QString& text)
{
    for (auto* item : dialog.findChildren<QAction*>())
    {
        if (item->text().remove('&') == text)
        {
            return item;
        }
    }
    return nullptr;
}
bool diagnosticContains(SourceEditorDialog& dialog, const QString& text)
{
    for (auto* edit : dialog.findChildren<QTextEdit*>())
    {
        if (edit->toPlainText().contains(text, Qt::CaseInsensitive))
        {
            return true;
        }
    }
    return false;
}
SourceEditorDialog* openEditor(LineflowEditorDialog& dialog, int row)
{
    auto* canvas = dialog.findChild<LineflowCanvas*>("lineflowCanvas");
    canvas->setCurrentIndex(dialog.model().index(row, 0));
    auto* button = dialog.findChild<QPushButton*>("editSourceCode");
    if (!button)
    {
        return nullptr;
    }
    button->click();
    return dialog.findChild<SourceEditorDialog*>("inlineSourceEditor");
}
} // namespace

class InlinePythonCodeTests final : public QObject
{
    Q_OBJECT
private slots:
    void occurrenceDraftAndParentPublication_data()
    {
        QTest::addColumn<int>("channels");
        QTest::addColumn<bool>("commitParent");
        QTest::newRow("simplex-apply") << 1 << true;
        QTest::newRow("duplex-apply") << 2 << true;
        QTest::newRow("simplex-cancel") << 1 << false;
        QTest::newRow("duplex-cancel") << 2 << false;
    }

    void occurrenceDraftAndParentPublication()
    {
        QFETCH(int, channels);
        QFETCH(bool, commitParent);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto previousDirectory = QDir::currentPath();
        QVERIFY(QDir::setCurrent(directory.path()));
        const auto        restoreDirectory = qScopeGuard([&] { QDir::setCurrent(previousDirectory); });
        ProcessorRegistry registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        SettingsWidgetRegistry widgets;
        auto                   persisted    = definitions(channels);
        int                    applications = 0;
        LineflowEditorDialog   dialog(persisted,
                                      registry,
                                      widgets,
                                      [&](const auto& baseline, const auto& candidate, const auto&, QString*) {
                                        if (baseline != persisted)
                                        {
                                            return false;
                                        }
                                        persisted = candidate;
                                        ++applications;
                                        return true;
                                      });
        dialog.show();
        QVERIFY(dialog.selectBlock("root"));
        const QString type    = channels == 1 ? "native.python-code" : "native.duplex-python-code";
        auto*         catalog = dialog.findChild<QTreeWidget*>("processorCatalog");
        QVERIFY(catalog);
        QTreeWidgetItem* paletteItem = nullptr;
        for (QTreeWidgetItemIterator it(catalog); *it; ++it)
        {
            if ((*it)->data(0, Qt::UserRole).toString() == type)
            {
                paletteItem = *it;
                break;
            }
        }
        QVERIFY(paletteItem);
        QVERIFY(paletteItem->parent());
        QCOMPARE(paletteItem->parent()->text(0), QString("General"));
        QVERIFY(paletteItem->parent()->parent());
        QCOMPARE(paletteItem->parent()->parent()->text(0), QString("Native"));

        QMimeData drag;
        drag.setData("application/x-termaster-processor", type.toUtf8());
        QVERIFY(dialog.model().dropAt(&drag, 0, channels == 2 ? "duplex" : "rx"));
        QString    error;
        const auto second = dialog.model().insertNode("root", -1, type, &error);
        QVERIFY2(!second.isEmpty(), qPrintable(error));
        const auto first = dialog.model().index(0, 0).data(LineflowEditorModel::NodeRole).toString();
        QCOMPARE(dialog.model().index(0, 0).data(LineflowEditorModel::CompositionKindRole).toString(),
                 QString("inline-source"));
        QCOMPARE(dialog.model().index(0, 0).data(LineflowEditorModel::InputCountRole).toInt(), channels);
        const auto secondBefore   = dialog.model().node("root", second);
        const auto registryBefore = registry.types().size();
        auto*      editor         = openEditor(dialog, 0);
        QVERIFY(editor);
        QVERIFY(!editor->findChild<QLineEdit*>("sourceFile")->isVisible());
        QCOMPARE(openEditor(dialog, 0), editor);
        QCOMPARE(dialog.findChildren<SourceEditorDialog*>("inlineSourceEditor").size(), 1);
        QCOMPARE(editor->findChild<QPlainTextEdit*>("sourceSource")->toPlainText(), Codeflow::templateSource(channels));
        action(*editor, "Check")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(editor->findChild<QLabel*>("sourceStatus")->text().startsWith("Checked inline draft"),
                                 10000);
        auto* initialForm = editor->findChild<SettingsFormModel*>();
        QVERIFY(initialForm);
        QVERIFY(initialForm->schema().fields().isEmpty());
        const auto capture = qEnvironmentVariable("TERMASTER_INLINE_PYTHON_CAPTURE");
        if (channels == 2 && commitParent && !capture.isEmpty())
        {
            QVERIFY(QDir().mkpath(capture));
            editor->raise();
            editor->activateWindow();
            QTest::qWait(100);
            QVERIFY(editor->grab().save(QDir(capture).filePath("InlinePythonCodeEditor.png")));
        }

        auto code = prefixProcessorSource(channels);
        code.replace(
            "    prefix =",
            "    count = Property(int, default=7, group=\"CustomProto/MoreData\", title=\"Block 69\")\n    prefix =");
        editor->findChild<QPlainTextEdit*>("sourceSource")->setPlainText(code);
        QVERIFY(action(*editor, "Check"));
        auto* toolbar = editor->findChild<QToolBar*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(toolbar);
        const auto buttons = [toolbar] {
            QStringList result;
            for (auto* item : toolbar->actions())
            {
                if (item->isVisible())
                {
                    result.append(item->text());
                }
            }
            return result;
        };
        const QStringList idle {"Save", "Check", "Test"};
        QCOMPARE(buttons(), idle);
        QVERIFY(editor->actions().contains(action(*editor, "Help")));
        QVERIFY(editor->actions().contains(action(*editor, "Apply")));
        action(*editor, "Check")->trigger();
        QCOMPARE(buttons(), QStringList({"Save", "Check", "Stop"}));
        QTRY_COMPARE_WITH_TIMEOUT(buttons(), idle, 10000);
        QVERIFY(editor->findChild<SettingsFormModel*>());
        auto* form = editor->findChild<SettingsFormModel*>();
        form->setValue("prefix", "inline-prefix");
        form->setValue("count", 13);
        // Selecting another occurrence must not redirect the open editor's callback.
        dialog.findChild<LineflowCanvas*>("lineflowCanvas")->setCurrentIndex(dialog.model().index(1, 0));
        QVERIFY(action(*editor, "Save"));
        action(*editor, "Save")->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(dialog.model()
                                      .node("root", first)
                                      .value("configuration")
                                      .toMap()
                                      .value("parameters")
                                      .toMap()
                                      .value("prefix")
                                      .toString(),
                                  QString("inline-prefix"),
                                  10000);
        const auto configuration = dialog.model().node("root", first).value("configuration").toMap();
        QCOMPARE(configuration.value("parameters").toMap().value("count").toInt(), 13);
        QCOMPARE(configuration.value("source").toMap().value("code").toString(), code);

        if (channels == 2 && commitParent)
        {
            auto scoped = registry.scoped(dialog.model().definitions(), &error);
            QVERIFY2(scoped, qPrintable(error));
            ProcessingRouter        router;
            QVariantMap             applied;
            TerminalProcessingPanel panel(*scoped,
                                          widgets,
                                          router,
                                          {
                                              {    "mode",                     "lineflow"},
                                              {"lineflow", QVariantMap {{"type", "root"}}}
            },
                                          [&](const QVariantMap&, const QVariantMap& candidate, QString*) {
                                              applied = candidate;
                                              return true;
                                          });
            panel.propertiesWidget()->show();
            panel.findChild<QToolButton*>("processingPropertiesToggle")->setChecked(true);
            auto* tree = panel.propertiesWidget()->findChild<QTableWidget*>("processingPropertyTable");
            QVERIFY(tree);
            QTableWidgetItem* countItem = nullptr;
            for (int row = 0; row < tree->rowCount(); ++row)
            {
                if (tree->item(row, 0)->text() == "Block 69")
                {
                    countItem = tree->item(row, 0);
                    break;
                }
            }
            QVERIFY(countItem);
            QVERIFY(countItem->row() > 0);
            const auto caption = tree->item(countItem->row() - 1, 0)->data(Qt::AccessibleTextRole).toString();
            QVERIFY2(caption.endsWith(" / CustomProto / MoreData"), qPrintable(caption));
            auto* count = panel.propertiesWidget()->findChild<SettingsFieldEditor*>(first + "/count");
            QVERIFY(count);
            QCOMPARE(count->value().toInt(), 13);
            const auto capture = qEnvironmentVariable("TERMASTER_PROPERTY_TREE_CAPTURE");
            if (!capture.isEmpty())
            {
                QVERIFY(QDir().mkpath(capture));
                panel.propertiesWidget()->resize(600, 800);
                tree->scrollToItem(countItem, QAbstractItemView::PositionAtCenter);
                panel.propertiesWidget()->raise();
                QTest::qWait(100);
                QVERIFY(panel.propertiesWidget()->grab().save(QDir(capture).filePath("PythonProperties.png")));
            }

            count->setValue(19);
            emit count->valueChanged();
            panel.propertiesWidget()->findChild<QToolButton*>("processingCollapseAll")->click();
            panel.propertiesWidget()->findChild<QToolButton*>("processingExpandAll")->click();
            QVERIFY2(panel.applyDraft(&error), qPrintable(error));
            QCOMPARE(applied.value("lineflow")
                         .toMap()
                         .value("overrides")
                         .toMap()
                         .value(first)
                         .toMap()
                         .value("parameters")
                         .toMap()
                         .value("count")
                         .toInt(),
                     19);
            QVERIFY(
                !applied.value("lineflow").toMap().value("overrides").toMap().value(first).toMap().contains("source"));
        }

        QVERIFY(!configuration.value("source").toMap().contains("file"));
        QCOMPARE(dialog.model().node("root", second), secondBefore);
        QCOMPARE(dialog.model().definitions().size(), 1);
        QCOMPARE(registry.types().size(), registryBefore);
        QCOMPARE(applications, 0);
        QCOMPARE(persisted, definitions(channels));
        QVERIFY(QDir(directory.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty());

        QPointer<SourceEditorDialog> closing(editor);
        editor->close();
        QTRY_VERIFY(closing.isNull());
        editor = openEditor(dialog, 0);
        QVERIFY(editor);
        action(*editor, "Check")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(editor->findChild<SettingsFormModel*>(), 10000);
        form = editor->findChild<SettingsFormModel*>();
        QCOMPARE(form->value("prefix").toString(), QString("inline-prefix"));
        QCOMPARE(form->value("count").toInt(), 13);
        if (channels == 2 && commitParent && !capture.isEmpty())
        {
            QVERIFY(QDir().mkpath(capture));
            catalog->expandAll();
            QTreeWidgetItem* visibleType = nullptr;
            for (QTreeWidgetItemIterator it(catalog); *it; ++it)
            {
                if ((*it)->data(0, Qt::UserRole).toString() == type && (*it)->parent()
                    && (*it)->parent()->text(0) == "General")
                {
                    visibleType = *it;
                    break;
                }
            }
            QVERIFY(visibleType);
            catalog->scrollToItem(visibleType, QAbstractItemView::PositionAtCenter);
            dialog.raise();
            dialog.activateWindow();
            QTest::qWait(100);
            QVERIFY(dialog.grab().save(QDir(capture).filePath("InlinePythonCodeDiagram.png")));
        }
        if (commitParent)
        {
            QVERIFY2(dialog.applyDraft(&error), qPrintable(error));
            QCOMPARE(applications, 1);
            QCOMPARE(persisted, dialog.model().definitions());
        }
        else
        {
            dialog.reject();
            QCOMPARE(applications, 0);
            QCOMPARE(persisted, definitions(channels));
        }
        QCOMPARE(persisted.size(), 1);
        QVERIFY(QDir(directory.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty());
    }

    void changedOccurrenceRejectsStaleEditor_data()
    {
        QTest::addColumn<bool>("rename");
        QTest::newRow("renamed") << true;
        QTest::newRow("configuration-replaced") << false;
    }

    void changedOccurrenceRejectsStaleEditor()
    {
        QFETCH(bool, rename);
        ProcessorRegistry registry;
        registerNativeProcessors(registry, "native");
        Codeflow::registerProvider(registry);
        SettingsWidgetRegistry widgets;
        int                    applications = 0;
        const auto             original     = definitions(1);
        LineflowEditorDialog dialog(original, registry, widgets, [&](const auto&, const auto&, const auto&, QString*) {
            ++applications;
            return true;
        });
        dialog.show();
        QVERIFY(dialog.selectBlock("root"));
        QString    error;
        const auto first = dialog.model().insertNode("root", -1, "native.python-code", &error);
        QVERIFY2(!first.isEmpty(), qPrintable(error));
        auto* editor = openEditor(dialog, 0);
        QVERIFY(editor);
        editor->findChild<QPlainTextEdit*>("sourceSource")
            ->setPlainText(Codeflow::templateSource(1) + "\n# stale draft\n");
        if (rename)
        {
            QVERIFY(dialog.model().renameNode("root", first, "Renamed Python", &error));
        }
        else
        {
            auto concurrent = dialog.model().node("root", first).value("configuration").toMap();
            concurrent.insert("concurrentMarker", true);
            QVERIFY(dialog.model().setNodeConfiguration("root", first, concurrent, &error));
        }
        const auto beforeApply = dialog.model().definitions();
        action(*editor, "Apply")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(diagnosticContains(*editor, "removed, renamed or changed"), 10000);
        QCOMPARE(dialog.model().definitions(), beforeApply);
        QCOMPARE(applications, 0);
        dialog.reject();
        QCOMPARE(applications, 0);
    }
};

QTEST_MAIN(InlinePythonCodeTests)
#include "InlinePythonCodeTests.moc"
