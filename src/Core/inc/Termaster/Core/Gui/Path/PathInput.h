#pragma once

#include <QPointer>
#include <QStringList>
#include <QWidget>

class QFileDialog;
class QLineEdit;
class QToolButton;

/** Raw editable path and an owned nonmodal chooser. Does not validate paths or write files. */
class PathInput final : public QWidget
{
    Q_OBJECT
public:
    enum class Mode
    {
        OpenFile,
        SaveFile,
        Directory
    };
    struct Options
    {
        Mode        mode = Mode::OpenFile;
        QString     title;
        QString     filter;
        QString     baseDirectory;
        QString     placeholderText;
        QStringList suggestions;
        bool        updateOnSelection = true;
    };

    explicit PathInput(const Options& options, QWidget* parent = nullptr);
    QLineEdit* lineEdit() const;
    QString    path() const;
    void       setPath(const QString& path);
    void       setBaseDirectory(const QString& directory);
    void       setReadOnly(bool readOnly);

    Q_SIGNAL void pathChanged(const QString& path);
    Q_SIGNAL void pathSelected(const QString& path);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    Options               _options;
    QLineEdit*            _line;
    QToolButton*          _browse;
    QPointer<QFileDialog> _dialog;

    void _choose();
    void _alignButton();
};
