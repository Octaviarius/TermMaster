#pragma once

#include <Termaster/Lineflow.h>
#include <memory>
#include <optional>

/** Byte gate. Disabled input completes successfully without output. */
class Gate final : public termaster::lineflow::Processor
{
public:
    static QByteArray                   schema();
    static void                         describe(termaster::lineflow::NodeType<Gate>& node);
    static std::unique_ptr<::Processor> create(const QVariantMap&         configuration,
                                               const ::Processor::Limits& limits,
                                               QString*                   error = nullptr);

private:
    termaster::lineflow::Output _output;
    bool                        _enabled = true;

    std::optional<QByteArray> _process(QByteArray input);
};
