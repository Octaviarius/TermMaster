#pragma once

#include <QString>

inline QString prefixProcessorSource(int channels)
{
    if (channels == 1)
    {
        return QStringLiteral(
            "from termaster import Processor, Property, Input, Output, handles\n\n\nclass Codeflow(Processor):\n"
            "    \"\"\"## Usage\n\n    Prepend UTF-8 text to each packet.\n\n"
            "    ## Example\n\n    Empty prefix preserves input 00 FF. Payload bytes are unchanged.\n    \"\"\"\n"
            "    prefix = Property(str, default=\"\", title=\"Prefix\", description=\"UTF-8 text prepended to each packet.\")\n"
            "    incoming = Input(bytes, title=\"Data\")\n    outgoing = Output(bytes, title=\"Data\")\n\n"
            "    @handles(incoming, output=outgoing)\n    def process(self, data: bytes):\n        return self.prefix.encode(\"utf-8\") + data\n");
    }
    return QStringLiteral(
        "from termaster import Processor, Property, Input, Output, handles\n\n\nclass Codeflow(Processor):\n"
        "    \"\"\"## Usage\n\n    Prepend UTF-8 text on Rx; preserve Tx packets.\n\n"
        "    ## Example\n\n    Empty prefix preserves input 00 FF. Payload bytes are unchanged.\n    \"\"\"\n"
        "    prefix = Property(str, default=\"\", title=\"Prefix\", description=\"UTF-8 text prepended to each packet.\")\n"
        "    rx_in = Input(bytes, title=\"Wire\", flow=\"rx\")\n    rx_out = Output(bytes, title=\"Data\", flow=\"rx\")\n"
        "    tx_in = Input(bytes, title=\"Data\", flow=\"tx\")\n    tx_out = Output(bytes, title=\"Wire\", flow=\"tx\")\n\n"
        "    @handles(rx_in, output=rx_out)\n    def receive(self, data: bytes):\n        return self.prefix.encode(\"utf-8\") + data\n\n"
        "    @handles(tx_in, output=tx_out)\n    def transmit(self, data: bytes):\n        return data\n");
}
