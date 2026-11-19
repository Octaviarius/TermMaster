# Packets, handlers and explicit output

`Input(type=bytes, *, title=None, flow=None)` and Output with the same signature
accept bytes only. Codeflow supports exactly 1×1 or paired 2×2 shapes.
`@handles(input, *, output=None)` binds a sync or async method to a declared Input.
It receives one owned byte packet, not decoded text or a complete stream message.

| Handler result | Output |
| --- | --- |
| bytes, bytearray, memoryview | One copied byte packet |
| `b""` | One explicit empty packet |
| None or empty list | No packet |
| list or tuple of byte buffers | Multiple packets in order |
| `self.output.emit(data)` then None | Packets routed through the chosen Output |

NUL, FF and arbitrary bytes are data. Strings, dictionaries and generators are
errors. Encode text explicitly. Returned packets require the decorator's output;
explicit routing uses the Output's `.emit(data)`. There is no public `ctx.emit`.
Do not mix explicit emission and returned packets in the same invocation.

Invocation outputs accumulate before publication. A handler failure prevents its
accumulated packets from being published. Output count and bytes must fit configured
limits. Background output has a separate lifetime and cannot be rolled back with
a later invocation error.

`self.ctx.currentpacket` is an immutable mapping of request, port and data during
a handler. Owned background tasks have no active packet. Do not retain packet
context assumptions beyond invocation completion.

This complete example suppresses the exact packet drop; otherwise it emits an
empty packet followed by the unchanged bytes.

```python
from termaster import Processor, Input, Output, handles

class Codeflow(Processor):
    incoming = Input()
    outgoing = Output()

    @handles(incoming)
    def process(self, data):
        if data == b"drop":
            return None
        self.outgoing.emit(b"")
        self.outgoing.emit(data)
        return None
```

The complete return-based variant below always emits two packets:

```python
from termaster import Processor, Input, Output, handles

class Codeflow(Processor):
    incoming = Input()
    outgoing = Output()

    @handles(incoming, output=outgoing)
    def process(self, data):
        return [b"", data]
```
