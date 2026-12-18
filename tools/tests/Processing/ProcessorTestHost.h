#pragma once

#include <Termaster/Core/Plugin/PluginHost.h>

class ProcessorTestHost final : public QObject, public PluginHost
{
public:
    QVariantMap workspaceSettings() const override
    {
        return {};
    }
    void showMessage(const QString&) override
    {
    }
    QObject* context() override
    {
        return this;
    }
    void registerTerminalType(TerminalType) override
    {
    }
    bool unregisterTerminalType(const QString&, QString*) override
    {
        return true;
    }
    void registerAction(Action) override
    {
    }
    void unregisterAction(const QString&) override
    {
    }
    void registerEditor(const QString&, EditorFactory) override
    {
    }
    void unregisterEditor(const QString&) override
    {
    }
    void showCreateTerminal(const QString&) override
    {
    }
    SerialDevice* selectedDevice(const QString&) override
    {
        return nullptr;
    }
    bool canCreateTerminal() const override
    {
        return false;
    }
    bool connectionRequested(const QString&) const override
    {
        return false;
    }
    bool hasSelectedTerminal(const QString&) const override
    {
        return false;
    }
    void connectSelectedTerminal() override
    {
    }
    void disconnectSelectedTerminal() override
    {
    }
    void closeSelectedTerminal() override
    {
    }
    void clearSelectedTerminal() override
    {
    }
    void showSelectedTerminalSettings() override
    {
    }
    void refreshTerminalActions() override
    {
    }
};
