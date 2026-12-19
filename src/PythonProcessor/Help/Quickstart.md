# First 1×1 processor

Create a reusable or inline processor, then check and test it before applying.

New Python Code nodes have no properties. Each synchronous handler returns
`data` unchanged, including empty packets. In a duplex node, Rx and Tx stay
separate. The example below adds a configurable prefix.

1. Open **Tools / New Codeflow…** for a reusable workspace definition, or drag
   **Native / General / Python Code (1×1)** into Lineflow for an inline occurrence.
2. For reusable source, select a source file and an existing Python executable.
   Set Class to `Codeflow`. Automatic selection requires one concrete subclass.
3. Replace the source with the complete example below. Select **Separate process**.
4. Click **Check**. Properties should show Prefix; Ports should show one Data
   input and output. Check imports the module: avoid unintended import-time work.
5. Set Prefix to `RX:`, choose UTF-8 input `hello`, then **Test**. Expect one
   packet containing `RX:hello`. With an empty prefix, HEX `00 FF` remains `00 FF`.
6. For reusable Codeflow, **Apply** checks, saves and publishes a catalog revision.
   For inline code, **Save** (Ctrl+S) updates the diagram draft; apply that
   outer diagram to persist the occurrence.

The prefix is added to every packet, including an empty input packet. This does
not assemble lines. Instance state is independent and configuration is immutable.
The preview shows the native form; it does not run the handler.

```python
from termaster import Processor, Property, Input, Output, handles

class Codeflow(Processor):
    prefix = Property(str, default="", title="Prefix", description="UTF-8 prefix for each packet")
    incoming = Input(bytes, title="Data")
    outgoing = Output(bytes, title="Data")

    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.prefix.encode("utf-8") + data
```

Review these topics before publishing external edits.

## Related topics

- [Packet semantics](help:processing.codeflow.packets)
- [Editor workflow](help:processing.codeflow.editor)
