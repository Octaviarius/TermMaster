#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QScopeGuard>
#include <QStandardItemModel>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QStyledItemDelegate>
#include <QSvgRenderer>
#include <QTest>
#include <QToolBar>
#include <QTreeView>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <Termaster/Core/Gui/Icons.h>
#include <Termaster/Core/Gui/Settings/SettingsWidgetRegistry.h>
#include <memory>

namespace
{
class IconProbeDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::initStyleOption;
};
QImage renderRow(const QStyledItemDelegate&  delegate,
                 const QStyleOptionViewItem& option,
                 const QModelIndex&          index,
                 qreal                       dpr)
{
    QImage result(option.rect.size() * dpr, QImage::Format_ARGB32_Premultiplied);
    result.setDevicePixelRatio(dpr);
    result.fill(option.palette.color(QPalette::Base));
    QPainter painter(&result);
    delegate.paint(&painter, option, index);
    return result;
}
} // namespace

class IconTests final : public QObject
{
    Q_OBJECT
private:
    Q_SLOT void registeredNavigationIcons()
    {
        using Role = SettingsWidgetRegistry::IconRole;
        SettingsWidgetRegistry widgets;
        const auto             star = Icons::icon("star");
        QVERIFY(!star.isNull());
        widgets.registerIcon("probe", "probe.star", star);
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, widgets.registerIcon("other", "probe.star", star));
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, widgets.registerIcon("probe", "probe.star", star));
        const auto icon = widgets.navigationIcon("probe", "id", "probe.star", Role::Page);
        widgets.removeIcons("probe");
        for (const auto size : {20, 25, 30, 40})
        {
            QCOMPARE(icon.pixmap(size).size(), QSize(size, size));
        }
        QTest::ignoreMessage(QtWarningMsg, "Unknown settings icon probe id probe.star");
        QCOMPARE(widgets.navigationIcon("probe", "id", "probe.star", Role::Page).pixmap(20).toImage(),
                 Icons::icon("sliders-horizontal").pixmap(20).toImage());
        QCOMPARE(widgets.navigationIcon("probe", "id", {}, Role::Category).pixmap(20).toImage(),
                 Icons::icon("app-window").pixmap(20).toImage());
    }

    Q_SLOT void cachedPaintingMatchesVectorAtFractionalOrigins()
    {
        const auto icon = Icons::icon("square-terminal", QColor(Qt::black));
        QFile      source(":/Termaster/Core/Icons/square-terminal.svg");
        QVERIFY(source.open(QIODevice::ReadOnly));
        auto svg = source.readAll();
        svg.replace("currentColor", "#000000");
        QSvgRenderer renderer(svg);
        QVERIFY(renderer.isValid());
        for (const qreal dpr : {1.0, 1.25, 1.5, 2.0})
        {
            for (const qreal shift : {0.0, 0.5})
            {
                QImage expected(QSize(48, 48) * dpr, QImage::Format_ARGB32_Premultiplied);
                expected.setDevicePixelRatio(dpr);
                expected.fill(Qt::transparent);
                auto        actual = expected;
                const QRect target(5, 7, 24, 24);
                {
                    QPainter painter(&expected);
                    painter.translate(shift, shift);
                    painter.setRenderHint(QPainter::Antialiasing);
                    renderer.render(&painter, target);
                }
                for (int repeat = 0; repeat < 2; ++repeat)
                {
                    actual.fill(Qt::transparent);
                    QPainter painter(&actual);
                    painter.translate(shift, shift);
                    icon.paint(&painter, target);
                    painter.end();
                    QCOMPARE(actual, expected);
                }
            }
        }
    }
    Q_SLOT void followsPaletteAndDeviceScale()
    {
        const auto original = QApplication::palette();
        const auto restore  = qScopeGuard([&] { QApplication::setPalette(original); });
        const auto icon     = Icons::icon("square-terminal");
        QVERIFY(!icon.isNull());
        QVERIFY(Icons::icon("missing-icon").isNull());
        for (const auto color : {QColor("#263245"), QColor("#e1e9f7")})
        {
            auto palette = original;
            palette.setColor(QPalette::Active, QPalette::ButtonText, color);
            palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#788493"));
            palette.setColor(QPalette::Active, QPalette::HighlightedText, QColor("#fefefe"));
            QApplication::setPalette(palette);
            for (const auto mode : {QIcon::Normal, QIcon::Active, QIcon::Disabled, QIcon::Selected})
            {
                const auto expected = color;
                for (const auto dpr : {1.0, 1.25, 1.5, 2.0})
                {
                    for (const auto size : {16, 24})
                    {
                        const auto pixmap = icon.pixmap(QSize(size, size), dpr, mode);
                        QCOMPARE(pixmap.size(), QSize(qRound(size * dpr), qRound(size * dpr)));
                        QCOMPARE(pixmap.devicePixelRatio(), dpr);
                        const auto image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
                        bool       found = false;
                        for (int y = 0; y < image.height(); ++y)
                        {
                            for (int x = 0; x < image.width(); ++x)
                            {
                                const auto pixel = image.pixelColor(x, y);
                                if (mode == QIcon::Disabled ?
                                        qAbs(pixel.alpha() - 102) <= 1 && qAbs(pixel.red() - expected.red()) <= 4
                                            && qAbs(pixel.green() - expected.green()) <= 4
                                            && qAbs(pixel.blue() - expected.blue()) <= 4 :
                                        pixel.alpha() > 250 && pixel.rgb() == expected.rgb())
                                {
                                    found = true;
                                }
                            }
                        }
                        QVERIFY(found);
                        QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
                    }
                }
            }
        }
    }

    Q_SLOT void settingsSelectionPreservesIconColor()
    {
        const auto             original = QApplication::palette();
        const auto             restore  = qScopeGuard([&] { QApplication::setPalette(original); });
        SettingsWidgetRegistry widgets;
        const auto             icon = widgets.navigationIcon("probe",
                                                             "id",
                                                             "square-terminal",
                                                             SettingsWidgetRegistry::IconRole::Page);
        QIcon                  plugin;
        plugin.addPixmap(Icons::icon("star", Qt::red).pixmap(20), QIcon::Normal);
        plugin.addPixmap(Icons::icon("star", Qt::green).pixmap(20), QIcon::Selected);
        widgets.registerIcon("probe", "probe.star", plugin);
        const auto star = widgets.navigationIcon("probe",
                                                 "id",
                                                 "probe.star",
                                                 SettingsWidgetRegistry::IconRole::Category);
        QCOMPARE(star.pixmap(20, QIcon::Selected).toImage(), plugin.pixmap(20).toImage());
        for (const auto color : {QColor(Qt::white), QColor(Qt::black)})
        {
            auto palette = original;
            palette.setColor(QPalette::Active, QPalette::ButtonText, color);
            palette.setColor(QPalette::Active, QPalette::HighlightedText, Qt::magenta);
            QApplication::setPalette(palette);
            QCOMPARE(icon.pixmap(24, 24, QIcon::Selected).toImage(),
                     Icons::icon("square-terminal", color).pixmap(24, 24).toImage());
        }
    }

    Q_SLOT void selectionPreservesNormalPixels()
    {
        const auto original = QApplication::palette();
        const auto restore  = qScopeGuard([&] { QApplication::setPalette(original); });
        for (const auto foreground : {QColor("#263245"), QColor("#e1e9f7")})
        {
            auto palette = original;
            palette.setColor(QPalette::Active, QPalette::ButtonText, foreground);
            palette.setColor(QPalette::Active, QPalette::HighlightedText, Qt::magenta);
            QApplication::setPalette(palette);
            for (const auto tint : {QColor(), QColor("#c53425")})
            {
                const auto icon   = Icons::processorBlock(false, false);
                const auto tinted = Icons::icon("square-terminal", tint);
                for (const auto& candidate : {icon, tinted})
                {
                    for (const auto dpr : {1.0, 1.25, 1.5, 2.0})
                    {
                        for (const auto state : {QIcon::Off, QIcon::On})
                        {
                            QCOMPARE(candidate.pixmap(QSize(24, 24), dpr, QIcon::Selected, state).toImage(),
                                     candidate.pixmap(QSize(24, 24), dpr, QIcon::Normal, state).toImage());
                            for (const auto shift : {0.0, 0.5})
                            {
                                QImage normal(QSize(40, 40) * dpr, QImage::Format_ARGB32_Premultiplied);
                                normal.setDevicePixelRatio(dpr);
                                normal.fill(Qt::transparent);
                                auto selected = normal;
                                for (const auto mode : {QIcon::Normal, QIcon::Selected})
                                {
                                    QPainter painter(mode == QIcon::Normal ? &normal : &selected);
                                    painter.translate(shift, shift);
                                    candidate.paint(&painter, QRect(5, 7, 24, 24), Qt::AlignCenter, mode, state);
                                }
                                QCOMPARE(selected, normal);
                            }
                        }
                    }
                }
            }
        }
    }

    Q_SLOT void processorShapesRemainDistinct()
    {
        const auto original = QApplication::palette();
        const auto restore  = qScopeGuard([&] { QApplication::setPalette(original); });
        for (const auto foreground : {QColor("#202020"), QColor("#eeeeee")})
        {
            auto palette = original;
            palette.setColor(QPalette::ButtonText, foreground);
            QApplication::setPalette(palette);
            for (const auto dpr : {1.0, 1.25, 1.5, 2.0})
            {
                QList<QImage> shapes;
                for (const bool composite : {false, true})
                {
                    for (const bool duplex : {false, true})
                    {
                        const auto icon   = Icons::processorBlock(composite, duplex);
                        const auto normal = icon.pixmap(QSize(16, 16), dpr, QIcon::Normal).toImage();
                        QVERIFY(!normal.isNull());
                        QVERIFY(!shapes.contains(normal));
                        shapes.append(normal);
                        QCOMPARE(icon.pixmap(QSize(16, 16), dpr, QIcon::Selected).toImage(), normal);
                        const auto faded = icon.pixmap(QSize(16, 16), dpr, QIcon::Disabled).toImage();
                        // Overlapping SVG strokes composite more than once at their intersections.
                        int normalAlpha  = 0;
                        int fadedAlpha   = 0;
                        for (int y = 0; y < faded.height(); ++y)
                        {
                            for (int x = 0; x < faded.width(); ++x)
                            {
                                normalAlpha += qAlpha(normal.pixel(x, y));
                                fadedAlpha  += qAlpha(faded.pixel(x, y));
                            }
                        }
                        QVERIFY(fadedAlpha > normalAlpha * 0.37 && fadedAlpha < normalAlpha * 0.48);
                    }
                }
            }
        }
    }

    Q_SLOT void disabledOpacity()
    {
        const auto original = QApplication::palette();
        const auto restore  = qScopeGuard([&] { QApplication::setPalette(original); });
        for (const auto tint : {QColor(), QColor("#172333")})
        {
            const auto icon = Icons::icon("square-terminal", tint);
            for (const auto foreground : {QColor("#263245"), QColor("#e1e9f7")})
            {
                auto palette = original;
                palette.setColor(QPalette::Active, QPalette::ButtonText, foreground);
                palette.setColor(QPalette::Disabled, QPalette::ButtonText, Qt::red);
                QApplication::setPalette(palette);
                for (const auto dpr : {1.0, 1.25, 1.5, 2.0})
                {
                    const auto normal   = icon.pixmap(QSize(24, 24), dpr, QIcon::Normal).toImage();
                    const auto disabled = icon.pixmap(QSize(24, 24), dpr, QIcon::Disabled).toImage();
                    int        checked  = 0;
                    for (int y = 0; y < normal.height(); ++y)
                    {
                        for (int x = 0; x < normal.width(); ++x)
                        {
                            const auto source = normal.pixelColor(x, y);
                            const auto faded  = disabled.pixelColor(x, y);
                            if (source.alpha() == 0)
                            {
                                QCOMPARE(faded.alpha(), 0);
                            }
                            if (source.alpha() == 255 && qAbs(faded.alpha() - 102) <= 1)
                            {
                                for (const auto background : {QColor("#ffffff"), QColor("#202733")})
                                {
                                    const auto composite = [&](const QColor& value) {
                                        QImage image(1, 1, QImage::Format_ARGB32_Premultiplied);
                                        image.fill(background);
                                        QPainter painter(&image);
                                        painter.fillRect(image.rect(), value);
                                        painter.end();
                                        return image.pixelColor(0, 0);
                                    };
                                    auto expected = source;
                                    expected.setAlphaF(0.40f);
                                    const auto actualComposite   = composite(faded);
                                    const auto expectedComposite = composite(expected);
                                    QVERIFY(qAbs(actualComposite.red() - expectedComposite.red()) <= 1);
                                    QVERIFY(qAbs(actualComposite.green() - expectedComposite.green()) <= 1);
                                    QVERIFY(qAbs(actualComposite.blue() - expectedComposite.blue()) <= 1);
                                }
                                ++checked;
                            }
                        }
                    }
                    QVERIFY(checked > 10);
                }
            }
        }
    }

    Q_SLOT void selectedItemIconsPreserveTint()
    {
        auto style = std::unique_ptr<QStyle>(QStyleFactory::create("Fusion"));
        QVERIFY(style);
        QStandardItemModel model;
        model.appendRow(new QStandardItem(Icons::icon("square-terminal", QColor("#c53425")), "Processor"));
        QTreeView view;
        view.setStyle(style.get());
        view.setModel(&model);
        IconProbeDelegate delegate;
        for (const auto active : {false, true})
        {
            QStyleOptionViewItem option;
            option.initFrom(&view);
            option.widget                 = &view;
            option.rect                   = QRect(0, 0, 300, 36);
            option.decorationSize         = QSize(20, 20);
            option.showDecorationSelected = true;
            option.state                  = QStyle::State_Enabled | QStyle::State_Selected;
            if (active)
            {
                option.state |= QStyle::State_Active | QStyle::State_HasFocus;
            }
            option.palette.setColor(QPalette::Highlight, QColor("#dedede"));
            option.palette.setColor(QPalette::HighlightedText, Qt::white);
            auto initialized = option;
            delegate.initStyleOption(&initialized, model.index(0, 0));
            const auto decoration = style->subElementRect(QStyle::SE_ItemViewItemDecoration, &initialized, &view);
            QVERIFY(!decoration.isEmpty());
            for (const auto dpr : {1.0, 1.25, 1.5, 2.0})
            {
                const auto image        = renderRow(delegate, option, model.index(0, 0), dpr);
                int        tintedPixels = 0;
                for (int y = qRound(decoration.top() * dpr); y < qRound((decoration.bottom() + 1) * dpr); ++y)
                {
                    for (int x = qRound(decoration.left() * dpr); x < qRound((decoration.right() + 1) * dpr); ++x)
                    {
                        if (image.pixelColor(x, y) == QColor("#c53425"))
                        {
                            ++tintedPixels;
                        }
                    }
                }
                QVERIFY(tintedPixels > 10);
            }
        }
    }

    Q_SLOT void nativeSelectedItemCapture()
    {
        const auto destination = qEnvironmentVariable("TERMASTER_SELECTION_CAPTURE");
        if (destination.isEmpty())
        {
            QSKIP("Selection capture is opt-in");
        }
        QVERIFY(QDir().mkpath(destination));
        QWidget window;
        window.setFixedSize(420, 180);
        auto* layout = new QVBoxLayout(&window);
        auto* tree   = new QTreeWidget(&window);
        tree->setHeaderHidden(true);
        tree->setIconSize(QSize(20, 20));
        auto* first = new QTreeWidgetItem(tree, QStringList {"Selected processor"});
        first->setIcon(0, Icons::icon("square-terminal"));
        auto* second = new QTreeWidgetItem(tree, QStringList {"Another processor"});
        second->setIcon(0, Icons::icon("sliders-horizontal"));
        auto* otherFocus = new QLineEdit("Focus target", &window);
        layout->addWidget(tree);
        layout->addWidget(otherFocus);
        auto palette = window.palette();
        palette.setColor(QPalette::Window, Qt::white);
        palette.setColor(QPalette::Base, Qt::white);
        palette.setColor(QPalette::Text, QColor("#172333"));
        palette.setColor(QPalette::Active, QPalette::Highlight, QColor("#3065a0"));
        palette.setColor(QPalette::Active, QPalette::HighlightedText, Qt::white);
        palette.setColor(QPalette::Inactive, QPalette::Highlight, QColor("#dedede"));
        palette.setColor(QPalette::Inactive, QPalette::HighlightedText, QColor("#172333"));
        window.setPalette(palette);
        tree->setCurrentItem(first);
        window.show();
        window.activateWindow();
        tree->setFocus();
        QTest::qWait(40);
        QVERIFY(window.grab().save(QDir(destination).filePath("SelectionActive.png")));
        otherFocus->setFocus();
        QTest::qWait(40);
        QVERIFY(window.grab().save(QDir(destination).filePath("SelectionUnfocused.png")));
    }

    Q_SLOT void nativeToolbarAndMenu()
    {
        const auto original = QApplication::palette();
        const auto scheme   = QApplication::styleHints()->colorScheme();
        const auto restore  = qScopeGuard([&] {
            QApplication::styleHints()->setColorScheme(scheme);
            QApplication::setPalette(original);
        });
        const auto capture  = qEnvironmentVariable("TERMASTER_APP_GUI_CAPTURE");
        for (const auto dark : {false, true})
        {
            QApplication::styleHints()->setColorScheme(dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
            auto palette = original;
            if (dark)
            {
                palette.setColor(QPalette::Window, QColor("#202733"));
                palette.setColor(QPalette::Button, QColor("#202733"));
                palette.setColor(QPalette::Base, QColor("#161b24"));
                palette.setColor(QPalette::WindowText, QColor("#e2e8f1"));
                palette.setColor(QPalette::Text, QColor("#e2e8f1"));
                palette.setColor(QPalette::ButtonText, QColor("#e2e8f1"));
                palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#758196"));
                palette.setColor(QPalette::Disabled, QPalette::Text, QColor("#758196"));
                palette.setColor(QPalette::Highlight, QColor("#354c69"));
                palette.setColor(QPalette::HighlightedText, QColor("#ffffff"));
            }
            QApplication::setPalette(palette);
            QWidget window;
            auto*   layout  = new QVBoxLayout(&window);
            auto*   toolbar = new QToolBar(&window);
            toolbar->setIconSize(QSize(24, 24));
            toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
            auto* menu = new QMenu(&window);
            menu->setWindowFlags(Qt::Widget);
            const QList<QPair<QString, QString>> actions {
                {   "square-terminal",  "New console"},
                {             "cable",   "New serial"},
                {           "network",   "New socket"},
                {              "play",      "Connect"},
                {            "square",   "Disconnect"},
                {         "rotate-cw",      "Restart"},
                {            "eraser", "Clear screen"},
                {"sliders-horizontal",     "Settings"},
                {                 "x",   "Close view"}
            };
            for (int index = 0; index < actions.size(); ++index)
            {
                if (index == 3 || index == 6)
                {
                    toolbar->addSeparator();
                    menu->addSeparator();
                }
                const auto& item   = actions[index];
                auto*       action = toolbar->addAction(Icons::icon(item.first), item.second);
                action->setToolTip(item.second);
                action->setEnabled(index != 4);
                menu->addAction(action);
                QVERIFY(!action->icon().pixmap(16, 16).isNull());
            }
            layout->addWidget(toolbar);
            layout->addWidget(menu, 0, Qt::AlignLeft);
            window.adjustSize();
            window.show();
            QTest::qWait(30);
            menu->setActiveAction(menu->actions().at(4));
            if (!capture.isEmpty())
            {
                QVERIFY(QDir().mkpath(capture));
                QVERIFY(window.grab().save(QDir(capture).filePath(dark ? "IconsDark.png" : "IconsLight.png")));
            }
        }
    }
};

QTEST_MAIN(IconTests)
#include "IconTests.moc"
