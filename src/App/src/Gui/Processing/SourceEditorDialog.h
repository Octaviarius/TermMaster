#pragma once
#include <QDialog>
#include <QVariantMap>
#include <Termaster/Core/Processing/ProcessorRegistry.h>
#include <functional>
#include <memory>
class SettingsWidgetRegistry;
/** Explicit source draft editor. Registry factories outlive this GUI-thread dialog. */
class SourceEditorDialog final : public QDialog
{
    Q_OBJECT
public:
    using Apply = std::function<bool(const QVariantMap&, const QVariantMap&, QString*)>;
    SourceEditorDialog(QVariantMap                                          definition,
                       std::shared_ptr<const ProcessorCatalog::SourceTools> tools,
                       ProcessorRegistry&                                   registry,
                       SettingsWidgetRegistry&                              widgets,
                       Apply                                                apply,
                       QWidget*                                             parent = nullptr);
    ~SourceEditorDialog() override;
    void          reject() override;
    void          setDefaultDirectory(QString directory);
    void          setDefinitions(QVariantMap definitions);
    void          setInlineMode(int channels);
    void          setWorkspaceDirectory(QString directory);
    QVariantMap   definition() const;
    QString       helpTopic() const;
    void          releaseEditors();
    Q_SIGNAL void helpRequested();
    Q_SIGNAL void restartRequested(const QString& id);
    Q_SIGNAL void stopRequested(const QString& id);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    struct Data;
    std::unique_ptr<Data> _data;
    void                  _check(bool applyAfter = false);
    void                  _test();
    void                  _preview(const QVariantMap& description);
    bool                  _save();
    void                  _apply();
    void                  _environment(int index);
};
