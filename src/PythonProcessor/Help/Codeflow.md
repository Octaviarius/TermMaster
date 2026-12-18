# Python Codeflow

Codeflow turns a Python Processor class into a byte-packet processor. Reusable
Codeflow belongs to the workspace catalog; inline **Python Code** belongs to one
diagram occurrence. PythonProcessor must be enabled and an existing compatible
Python installation available. Native processors do not require Python.

## Try a packet

Open the [first processor](help:processing.codeflow.quickstart) and run **Check** in the source editor. Set **Prefix** to `RX:`, choose UTF-8 input and use **Test**.

| Input | Prefix | Output |
| --- | --- | --- |
| `hello` | `RX:` | `RX:hello` |
| `hello` | Empty | `hello` |
| Empty packet | `RX:` | `RX:` |

The handler receives one byte packet at a time. It can drop it, return one packet or produce several. A prefix applies to every packet. To prefix each complete line, place a [Delimiter Framer](help:processing.framing) before the Python node.

Help previews let you edit sample values without running Python. **Check** imports the module, so use trusted source. **Test** runs a separate instance without sending data to the terminal.

## Related topics

- [Author a processor module](help:processing.codeflow.authoring) — Source layout, packaging, registration and offline tests
- [Quick start](help:processing.codeflow.quickstart) — Create, check, test and apply a 1×1 processor
- [Paired ports](help:processing.codeflow.paired) — Rx/Tx declarations and routing
- [Property reference](help:processing.codeflow.properties) — Types, defaults, constraints and native editors
- [Conditional fields](help:processing.codeflow.conditions) — Finite selectors and inactive values
- [Packets and handlers](help:processing.codeflow.packets) — Empty, multiple and explicit outputs
- [Asynchronous lifecycle](help:processing.codeflow.lifecycle) — Tasks, timers, shutdown and logging
- [Catalog children](help:processing.codeflow.children) — Declared Node calls in published Process Codeflow
- [Execution and environments](help:processing.codeflow.execution) — Process/Embedded, imports and packages
- [Editor workflow](help:processing.codeflow.editor) — Check, Test, Save, Apply and conflicts
- [Complete recipes](help:processing.codeflow.recipes) — Bounded framing and binary conversion
- [Troubleshooting](help:processing.codeflow.troubleshooting) — Concrete failures and corrective actions
