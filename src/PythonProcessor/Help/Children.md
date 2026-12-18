# Declared catalog children with Node

`Node(id, **configuration)` declares a fixed catalog dependency as a class attribute.
Use it only in a **published workspace Codeflow with Separate process execution**.
Inline Python Code rejects declared children; Embedded rejects them during Check
and provider validation. No dynamic undeclared registry lookup is exposed.

## Dependencies and calls

The referenced catalog definition must exist. Native and saved Lineflow catalog
entries can be dependencies. Registry preparation retains factories/plugin leases
for the execution lifetime. Display names are not stable catalog IDs.

```text
await self.child.process(data, port=0, with_ports=False)
```

Default results are a bounded list of owned bytes, including zero outputs and
empty packets. with_ports=True returns immutable records with `.data` and `.port`.
Input port must be 0 or 1 and supported by the child. Sequential awaits preserve
call ordering. Async start() can call children while host control/RPC continues.

Backpressure is retried fairly within bounded queues; deadlines still apply.
The queue permits at most 256 pending calls and four packet byte budgets. Do not
accumulate unbounded intermediate results. Child configuration must match its schema.

## Encoder and pacer recipe

The complete recipe encodes each packet, then invokes a native pacer. Automated
help tests replace child transport with a bounded synthetic fixture; actual runtime
resolves these declared catalog IDs. This is not real-device delivery acceptance.

```python
from termaster import Processor, Input, Output, Node, handles

class Codeflow(Processor):
    incoming = Input()
    outgoing = Output()
    encoder = Node("native.hex-encoder", separator="")
    pacer = Node("native.pacer", byteDelayMs=10)

    @handles(incoming, output=outgoing)
    async def process(self, data):
        result = []
        for encoded in await self.encoder.process(data):
            result.extend(await self.pacer.process(encoded))
        return result
```

## Paired child routing

For a paired child, select its input lane and route returned ports deliberately:

```python
from termaster import Processor, Input, Output, Node, handles

class Codeflow(Processor):
    rx = Input(flow="rx")
    tx = Input(flow="tx")
    rxout = Output(flow="rx")
    txout = Output(flow="tx")
    child = Node("workspace.my-paired-lineflow")

    async def route(self, data, port):
        for item in await self.child.process(data, port=port, with_ports=True):
            target = self.rxout if item.port == 0 else self.txout
            target(item.data)

    @handles(rx)
    async def receive(self, data):
        await self.route(data, 0)

    @handles(tx)
    async def transmit(self, data):
        await self.route(data, 1)
```

Replace workspace.my-paired-lineflow with an actual paired definition ID before
Check/Apply; it is a placeholder, not a bundled processor.
