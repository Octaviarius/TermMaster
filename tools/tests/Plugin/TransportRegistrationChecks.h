#pragma once

#include <QTest>
#include <Termaster/Core/Plugin/Plugin.h>

/** Derive every fault position from the actual backend contribution set. */
template <typename Transport, typename Host>
void checkTransportRegistration()
{
    Host      host;
    Transport plugin;
    plugin.setHost(&host);
    QString error;
    QVERIFY2(plugin.startup(&error), qPrintable(error));
    auto       positions = host.editors.keys() + QStringList {"type"} + host.actions.keys() + QStringList {"refresh"};
    const auto actions   = host.actions.keys();
    const auto editors   = host.editors.keys();
    QVERIFY(plugin.shutdown(&error));

    for (const auto& position : positions)
    {
        host.failRegistration = position;
        error.clear();
        QVERIFY2(!plugin.startup(&error), qPrintable(position));
        QVERIFY(!error.isEmpty());
        QCOMPARE(plugin.state(), Plugin::State::Failed);
        QVERIFY(host.type.id.isEmpty() && host.actions.isEmpty() && host.editors.isEmpty());
        QVERIFY(plugin.shutdown(&error));
        host.failRegistration.clear();
        QVERIFY2(plugin.startup(&error), qPrintable(error));
        QCOMPARE(host.actions.keys(), actions);
        QCOMPARE(host.editors.keys(), editors);
        QVERIFY(plugin.shutdown(&error));
    }

    host.failRegistration = "refresh";
    host.removalAllowed   = false;
    QVERIFY(!plugin.startup(&error));
    QVERIFY(error.contains("Synthetic persistence failure"));
    QVERIFY(!plugin.startup(&error));
    QCOMPARE(host.actions.keys(), actions);
    QCOMPARE(host.editors.keys(), editors);
    host.removalAllowed = true;
    QVERIFY(plugin.shutdown(&error));
    QVERIFY(host.type.id.isEmpty() && host.actions.isEmpty() && host.editors.isEmpty());
}
