#pragma once

#include <QJsonObject>
#include <QStringList>
#include <QUrl>
#include <QWidget>
#include <memory>

class QHelpEngine;
class ProcessorRegistry;

/** Offline Qt Help navigation. Collection and search workers belong to this widget. */
class HelpBrowser : public QWidget
{
    Q_OBJECT
public:
    explicit HelpBrowser(QWidget* parent = nullptr);
    ~HelpBrowser() override;

    /** Borrow the GUI-thread registry for live processor references. */
    void        setProcessorRegistry(ProcessorRegistry* registry);
    bool        addDocumentation(const QString& qch, QString* error = nullptr);
    bool        removeDocumentation(const QString& namespaceName, QString* error = nullptr);
    QStringList namespaces() const;
    bool        openTopic(const QString& id);
    void openGenerated(const QString& id, const QString& title, const QString& markdown, const QJsonObject& node = {});
    QString      currentTopic() const;
    QHelpEngine& engine();

signals:
    void externalLinkRequested(const QUrl& url);

protected:
    void changeEvent(QEvent* event) override;

private:
    struct Data;
    std::unique_ptr<Data> _data;

    void _applyPalette();
    void _formatArticle(const QUrl& url);
    void _openUrl(const QUrl& url);
    void _updateStatus();
    void _rebuildNavigation();
    void _clearPreview();
    void _updatePreview(const QUrl& source = {});
};
