# Python Codeflow

Codeflow turns a Python Processor class into a byte-packet processor. Reusable
Codeflow belongs to the workspace catalog; inline **Python Code** belongs to one
diagram occurrence. PythonProcessor must be enabled and an existing compatible
Python installation available. Native processors do not require Python.

## Previews and packet boundaries

Studio previews show native configuration controls and read-only example source with Copy.
They do not execute Python. Use the source editor's explicit **Test** action.

![Source editor and path inputs](Images/SourceEditor-100.png)

![Packet processing boundary](Images/PacketFlow.png)

Diagram source (Mermaid):

```mermaid
flowchart LR
    A[Owned byte packet] --> B[Input handler]
    P[Immutable typed properties] --> B
    B --> C[Zero or more owned output packets]
```

Transport chunks may split protocol frames and UTF-8 characters. Use explicit
bounded buffering or framing when completeness matters. There is no implicit
text decoding, general application scripting API, general N/M typed-port support,
live mutable configuration or generator streaming.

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
