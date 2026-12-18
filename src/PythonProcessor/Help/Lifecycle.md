# Lifecycle, tasks, timers and logging

Initialize instance state in start(), never a custom __init__. Hosts reject an
overridden SDK constructor. start() and stop() may be synchronous or async. Input
admission waits for successful startup. Use instance fields rather than mutable
class attributes to keep occurrences independent.

## Owned work and packet context

| API | Contract |
| --- | --- |
| `ctx.log(message, level="info")` | Diagnostics; string message truncated to 8,192 characters |
| `ctx.create_task(awaitable)` | Owned asyncio task; task exceptions are logged |
| `ctx.timer(delay, callback, repeat=False)` | Owned timer; positive finite seconds; callback can be async |
| `ctx.cancelled` | True once context shutdown starts |
| `ctx.currentpacket` | Immutable request/port/data mapping during handler, otherwise None |

Use ctx.create_task to register owned work. Owned tasks may publish unsolicited
output with `self.outgoing(bytes)`. This is lifetime traffic, not the result
of the last input, and has no current packet. Bound production rate and buffers.
Retain the returned task when it needs earlier explicit cancellation. The host owns
Context construction and close(); normal processor code uses self.ctx and leaves
context shutdown to the host.

## Shutdown and cancellation

Shutdown cancels pending startup/invocations, closes the context (cancelling and
joining owned tasks), then calls stop(). Once stopping starts, task creation,
child calls and emission fail. Use finally for cleanup; do not suppress cancellation
indefinitely. stop() is for cleanup, not sending final packets.

Process mode enforces deadlines through process cleanup for noncooperative code.
Embedded cannot forcibly interrupt loops or native calls: await or terminate and
ensure native work returns. asyncio.to_thread is not forced cancellation; executor
work must really finish before shutdown acknowledges quiescence.

## Logging example

The process host redirects stdout to diagnostics; prefer ctx.log. Keep terminal
payloads and secrets out of routine logs. This example uses synthetic counters.

```python
import asyncio
from termaster import Processor, Input, Output, handles

class Codeflow(Processor):
    incoming = Input()
    outgoing = Output()

    def start(self):
        self.count = 0
        self.ctx.create_task(self.background())
        self.ctx.timer(0.01, self.tick)

    async def background(self):
        try:
            while not self.ctx.cancelled:
                await asyncio.sleep(1)
        finally:
            self.ctx.log("Background task drained")

    def tick(self):
        self.ctx.log("Timer fired")

    @handles(incoming, output=outgoing)
    async def process(self, data):
        await asyncio.sleep(0)
        self.count += 1
        return data

    async def stop(self):
        await asyncio.sleep(0)
        self.ctx.log(f"Stopped after {self.count} packets")
```
