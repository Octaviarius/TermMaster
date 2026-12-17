#include "Gui/Settings/SettingsDialog.h"

#include <QDialogButtonBox>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeView>
#include <QtTest>
#include <Termaster/Core/Gui/Settings/SettingsFormWidget.h>

namespace
{
SettingsRegistry fixture()
{
    SettingsRegistry registry("app");
    registry.registerLayout("app", SettingsLayout(R"(version: 1
type: termaster.settings-layout
description: Shared titles
content:
  categories:
    - {id: first, title: Same, icon: plug}
    - {id: second, title: Same, icon: star}
  windows:
    workspace: {title: Workspace settings, initial: port}
)"));
    registry.registerSchema("app",
                            std::make_shared<const SettingsSchema>(R"(version: 1
type: termaster.settings-schema
description: Serial
content:
  type: object
  title: Port
  x-page: {id: port, category: first, icon: cable, scopes: [workspace]}
  x-groups: [{id: communication, title: Communication}]
  properties:
    speed: {title: Baud rate, type: integer, minimum: 1, default: 115200, x-group: communication}
)"),
                            {"app", "serial"});
    registry.registerSchema("app",
                            std::make_shared<const SettingsSchema>(R"(version: 1
type: termaster.settings-schema
description: Appearance
content:
  type: object
  title: Appearance
  x-page: {id: appearance, category: second, scopes: [workspace]}
  properties:
    cursor: {title: Cursor shape, type: string, default: Block}
)"),
                            {"app", "appearance"});
    return registry;
}
} // namespace

class RegisteredSettingsTests final : public QObject
{
    Q_OBJECT

private slots:
    void navigation()
    {
        SettingsWidgetRegistry widgets;
        Settings               settings(QString {});
        SettingsDialog         dialog(widgets, {});
        const auto             tree = fixture().resolve().project({SettingsLayout::Scope::Workspace});
        const auto             bind = [&](const auto& binding) { return settings.node(binding.node); };
        dialog.setTree(tree, bind);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QCOMPARE(dialog.windowTitle(), "Workspace settings");
        QCOMPARE(dialog.currentPage(), "port");
        auto* navigation = dialog.findChild<QTreeView*>("settingsTree");
        QCOMPARE(navigation->model()->rowCount(), 2);
        QCOMPARE(dialog.findChildren<SettingsFormWidget*>().size(), 1);
        auto* search = dialog.findChild<QLineEdit*>("settingsSearch");
        search->setText("no match");
        QVERIFY(dialog.currentPage().isEmpty());
        search->setText("CURSOR");
        QCOMPARE(dialog.currentPage(), "appearance");
        search->clear();
        dialog.setTree(tree, bind);
        QCOMPARE(dialog.currentPage(), "appearance");
        navigation->setFocus();
        QTest::keyClick(navigation, Qt::Key_Home);
        QCOMPARE(dialog.currentPage(), "port");
        const auto capture = qEnvironmentVariable("TERMASTER_LAYOUT_CAPTURE");
        if (!capture.isEmpty())
        {
            QVERIFY(dialog.grab().save(capture));
        }
    }
};

QTEST_MAIN(RegisteredSettingsTests)
#include "RegisteredSettingsTests.moc"
