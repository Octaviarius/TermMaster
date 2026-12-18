# Packets, handlers and explicit output

`Input(type=bytes, *, title=None, flow=None, description=None)` and
`Output(type=bytes, *, title=None, flow=None, description=None)` accept bytes only.
Use `title` for the port label and `description` for the text shown by
`{{node.inputs}}` and `{{node.outputs}}` in a node article. Codeflow supports exactly 1×1 or paired 2×2 shapes.
`@handles(input, *, output=None)` binds a sync or async method to a declared Input.
It receives one owned byte packet, not decoded text or a complete stream message.

## Results and admission

| Handler result | Output |
| --- | --- |
| bytes, bytearray, memoryview | One copied byte packet |
| `b""` | One explicit empty packet |
| None or empty list | No packet |
| list or tuple of byte buffers | Multiple packets in order |
| `self.output(data)` then None | Packets routed through the chosen Output |

NUL, FF and arbitrary bytes are data. Strings, dictionaries and generators are
errors. Encode text explicitly. Returned packets require the decorator's output.
A returned batch is validated before publication. Explicit calls immediately
attempt queue admission. An accepted packet remains published if the handler
later raises. Finish with None after explicit routing.

Check `result.status` against `SendStatus.Accepted`, `SendStatus.WouldBlock`
and `SendStatus.Closed`. In an async handler, use `await self.output(data)`
to wait for capacity. Each result can be awaited once. Discarding a refusal
never schedules a retry. Admission does not confirm delivery to a device.

## Packet context

`self.ctx.currentpacket` is an immutable mapping of request, port and data during
a handler. Owned background tasks have no active packet. Do not retain packet
context assumptions beyond invocation completion.

## Explicit output example

This complete example suppresses the exact packet drop; otherwise it emits an
empty packet followed by the unchanged bytes.

```python
from termaster import Processor, Input, Output, handles

class Codeflow(Processor):
    incoming = Input()
    outgoing = Output()

    @handles(incoming)
    async def process(self, data):
        if data == b"drop":
            return None
        await self.outgoing(b"")
        await self.outgoing(data)
        return None
```

## Returned packet example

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
