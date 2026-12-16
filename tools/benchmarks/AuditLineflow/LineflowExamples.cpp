#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <Termaster/Core/Processing/Processor.h>
#include <algorithm>
#include <cstdio>

// clang-format off
#include <windows.h>
#include <psapi.h>
// clang-format on

class Example final : public Processor
{
public:
    explicit Example(int kind) : _kind(kind)
    {
    }
    QVariantMap configuration() const override
    {
        return {
            {"prefix", _prefix},
            { "check",  _check}
        };
    }
    int inputCount() const override
    {
        return _kind == 8 ? 2 : 1;
    }
    int outputCount() const override
    {
        return inputCount();
    }
    QString diagnostics() const override
    {
        return _diagnostic;
    }
    AcceptResult accept(Chunk input, Callbacks callbacks) override
    {
        if (_stopped || input.port < 0 || input.port >= inputCount() || input.bytes.size() > 65536)
        {
            return AcceptResult::Rejected;
        }
        auto              data = std::move(input.bytes);
        QString           error;
        QList<QByteArray> outputs;
        switch (_kind)
        {
            case 0:
                outputs.append(data);
                break;
            case 1:
                outputs.append(data.toUpper());
                break;
            case 2:
                outputs.append(data.replace("ab", "XY"));
                break;
            case 3:
                if (!data.startsWith('#'))
                {
                    outputs.append(data);
                }
                break;
            case 4:
            case 5:
            {
                if (data.size() > 65536 - _pending.size())
                {
                    _pending.clear();
                    error = QString::fromLatin1("frame byte limit exceeded, buffer reset");
                    break;
                }
                _pending.append(data.constData(), data.size());
                qsizetype start = 0;
                while (start < _pending.size())
                {
                    const auto end = _kind == 4 ? _pending.indexOf('\n', start) + 1 :
                                                  start + 1 + static_cast<unsigned char>(_pending.at(start));
                    if (!end || end > _pending.size())
                    {
                        break;
                    }
                    if (outputs.size() >= 1024)
                    {
                        _pending.clear();
                        error = QString::fromLatin1("frame count limit exceeded, buffer reset");
                        break;
                    }
                    const auto offset = start + (_kind == 5 ? 1 : 0);
                    outputs.append(_pending.mid(offset, end - offset));
                    start = end;
                }
                if (error.isEmpty())
                {
                    _pending.remove(0, start);
                }
                break;
            }
            case 6:
            {
                if (_check)
                {
                    if (!verify(data))
                    {
                        error = QString::fromLatin1("checksum mismatch");
                    }
                    else
                    {
                        outputs.append(data.first(data.size() - 1));
                    }
                    break;
                }
                unsigned char sum = 0;
                for (auto byte : data)
                {
                    sum += static_cast<unsigned char>(byte);
                }
                data.append(char(sum));
                outputs.append(data);
                break;
            }
            case 7:
                outputs.append(_prefix + data);
                break;
            case 8:
                outputs.append(input.port == 0 ? data.toUpper() : data.toLower());
                break;
            case 9:
                if (data.startsWith('!'))
                {
                    _diagnostic = QString::fromLatin1("invalid packet");
                    error       = _diagnostic;
                }
                else
                {
                    outputs.append(data);
                }
                break;
        }
        if (error.isEmpty())
        {
            for (auto& output : outputs)
            {
                callbacks.output({std::move(output), input.port});
            }
        }
        callbacks.completed(error);
        return AcceptResult::Accepted;
    }
    void cancel(std::function<void()> ready) override
    {
        _stopped = true;
        _pending.clear();
        if (ready)
        {
            ready();
        }
    }
    void setPrefix(QByteArray prefix)
    {
        _prefix = std::move(prefix);
    }
    void setCheck(bool check)
    {
        _check = check;
    }
    static bool verify(const QByteArray& data)
    {
        if (data.isEmpty())
        {
            return false;
        }
        unsigned char sum = 0;
        for (auto byte : data.first(data.size() - 1))
        {
            sum += static_cast<unsigned char>(byte);
        }
        return sum == static_cast<unsigned char>(data.back());
    }

private:
    int        _kind;
    QByteArray _pending;
    QByteArray _prefix = "P:";
    QString    _diagnostic;
    bool       _stopped = false;
    bool       _check   = false;
};

int main(int argc, char** argv)
{
    QCoreApplication  app(argc, argv);
    QJsonArray        rows;
    const QStringList names = {"Pass",
                               "Upper",
                               "Replace",
                               "Filter",
                               "Delimiter",
                               "Binary",
                               "Checksum",
                               "Parameters",
                               "Duplex",
                               "Diagnostics"};
    for (int kind = 0; kind < names.size(); ++kind)
    {
        Example instance(kind);
        if (kind == 7)
        {
            instance.setPrefix(QByteArray("Q:"));
        }
        QByteArray              payload = kind == 5 ? QByteArray("\x03"
                                                                 "ab\0",
                                                                 4) :
                                                      QByteArray("abZ\0\n", 5);
        QList<Processor::Chunk> result;
        QString                 failure;
        auto                    invoke = [&](QByteArray data, int port = 0) {
            result.clear();
            failure.clear();
            return instance.accept({std::move(data), port},
                                   {[&](Processor::Chunk c) { result.append(std::move(c)); },
                                    [&](QString e) { failure = e; }});
        };
        invoke(payload);
        const QList<QByteArray> expected = {payload,
                                            payload.toUpper(),
                                            QByteArray("XYZ\0\n", 5),
                                            payload,
                                            payload,
                                            QByteArray("ab\0", 3),
                                            payload + QByteArray(1, char(39)),
                                            QByteArray("Q:") + payload,
                                            payload.toUpper(),
                                            payload};
        if (!failure.isEmpty() || result.size() != 1 || result[0].bytes != expected[kind])
        {
            return 10 + kind;
        }
        if (kind == 6)
        {
            instance.setCheck(true);
            invoke(expected[kind]);
            if (!failure.isEmpty() || result.size() != 1 || result[0].bytes != payload)
            {
                return 30;
            }
            invoke("bad");
            if (failure.isEmpty() || !result.isEmpty())
            {
                return 30;
            }
            instance.setCheck(false);
        }
        if (kind == 7 && instance.configuration().value("prefix").toByteArray() != QByteArray("Q:"))
        {
            return 36;
        }
        if (kind == 8)
        {
            invoke(payload, 1);
            if (result[0].bytes != payload.toLower() || result[0].port != 1)
            {
                return 31;
            }
        }
        if (kind == 9)
        {
            invoke("!");
            if (failure.isEmpty() || instance.diagnostics().isEmpty())
            {
                return 32;
            }
        }
        if (kind == 3)
        {
            invoke("#drop");
            if (!result.isEmpty())
            {
                return 33;
            }
        }
        if (kind == 4 || kind == 5)
        {
            invoke(payload.first(1));
            if (!result.isEmpty())
            {
                return 34;
            }
            invoke(payload.sliced(1));
            if (result.size() != 1 || result[0].bytes != expected[kind])
            {
                return 35;
            }
        }
        if (kind == 4)
        {
            invoke(QByteArray(65536, 'x'));
            if (!failure.isEmpty() || !result.isEmpty())
            {
                return 41;
            }
            invoke("\n");
            if (failure.isEmpty() || !result.isEmpty())
            {
                return 42;
            }
            invoke("new\n");
            if (result.size() != 1 || result.first().bytes != "new\n")
            {
                return 43;
            }
        }
        if (kind == 5)
        {
            invoke(QByteArray(1025, '\0'));
            if (failure.isEmpty() || !result.isEmpty())
            {
                return 44;
            }
            invoke(QByteArray(1, '\0'));
            if (result.size() != 1 || !result.first().bytes.isEmpty())
            {
                return 45;
            }
        }
        QList<qint64> samples;
        QElapsedTimer total;
        total.start();
        for (int n = 0; n < 10000; ++n)
        {
            QElapsedTimer timer;
            timer.start();
            invoke(payload);
            samples.append(timer.nsecsElapsed());
        }
        auto elapsed = total.nsecsElapsed();
        std::sort(samples.begin(), samples.end());
        PROCESS_MEMORY_COUNTERS memory {};
        GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
        rows.append(QJsonObject {
            {                  "case",                       names[kind]},
            {            "iterations",                             10000},
            {                "p50_us",            samples[5000] / 1000.0},
            {                "p95_us",            samples[9500] / 1000.0},
            {                "p99_us",            samples[9900] / 1000.0},
            {             "packets_s",                    1e13 / elapsed},
            {     "working_set_bytes",     double(memory.WorkingSetSize)},
            {"peak_working_set_bytes", double(memory.PeakWorkingSetSize)}
        });
        if (kind == 4 || kind == 5)
        {
            invoke(payload.first(1));
            if (!result.isEmpty())
            {
                return 46;
            }
        }
        bool cancelled = false;
        instance.cancel([&] { cancelled = true; });
        if (!cancelled || invoke(payload) != Processor::AcceptResult::Rejected)
        {
            return 40;
        }
    }
    auto json = QJsonDocument(rows).toJson();
    fwrite(json.constData(), 1, size_t(json.size()), stdout);
}
