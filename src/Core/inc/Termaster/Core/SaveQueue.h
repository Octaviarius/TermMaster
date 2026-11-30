#pragma once

#include <QObject>
#include <QString>
#include <functional>
#include <memory>

/** Application-owned ordered disk worker. Enqueue/flush/completions use the owner
 * thread. Jobs own their input and must never access GUI or live settings objects.
 * Destroy after document owners; flush does not require event-loop delivery.
 */
class SaveQueue final : public QObject
{
public:
    using Work       = std::function<QString()>;
    using Completion = std::function<void(const QString&)>;

    explicit SaveQueue(QObject* parent = nullptr);
    ~SaveQueue() override;
    Q_DISABLE_COPY_MOVE(SaveQueue)

    bool enqueue(Work work, Completion completion, QString* error = nullptr);
    void flush();
    void setErrorHandler(Completion handler);

private:
    struct Data;
    std::unique_ptr<Data> _data;
    void                  _complete();
};
