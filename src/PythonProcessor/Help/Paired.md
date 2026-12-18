# Paired 2×2 Rx and Tx

Use **Python Code (2×2)** for an inline paired occurrence, or declare two inputs
and two outputs in reusable Codeflow. The inline variant fixes the required shape.

## Lane identity

| Lane | Meaning | Runtime index |
| --- | --- | --- |
| Rx | Device to terminal | 0 |
| Tx | Terminal to device | 1 |

Each side requires one `flow="rx"` and one `flow="tx"`. Runtime enumeration orders
Rx before Tx regardless of declaration order. Titles are presentation text;
attribute names identify ports. Diagram rotation does not change lane identity.
Every input needs exactly one handler; its output must be a declared Output.

## Test both directions

In Test, select Rx with prefix `R:`: `00 FF` becomes `52 3A 00 FF` on port 0.
Select Tx with prefix `T:`: it becomes `54 3A 00 FF` on port 1. Empty prefixes
preserve binary payloads on both lanes.

```python
from termaster import Processor, Property, Input, Output, handles

class Codeflow(Processor):
    rx_prefix = Property(str, default="", title="Rx prefix", group="Receive", order=0)
    tx_prefix = Property(str, default="", title="Tx prefix", group="Transmit", order=1)
    receive = Input(bytes, title="Device → terminal", flow="rx")
    transmit = Input(bytes, title="Terminal → device", flow="tx")
    received = Output(bytes, title="Processed Rx", flow="rx")
    transmitted = Output(bytes, title="Processed Tx", flow="tx")

    @handles(receive, output=received)
    def on_receive(self, data):
        return self.rx_prefix.encode("utf-8") + data

    @handles(transmit, output=transmitted)
    def on_transmit(self, data):
        return self.tx_prefix.encode("utf-8") + data
```

## Concurrent handlers

Different ports may have asynchronous work pending concurrently. Do not assume
global cross-lane ordering. Shared state may need coordination when an await
interleaves operations. [Explicit output](help:processing.codeflow.packets) can
route to another output; method names alone do not assign flow.
