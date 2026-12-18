# Author a Python processor module

Create a source module, test its packet contract offline, then publish the checked
revision in the workspace catalog. Python processors use the bundled `termaster`
SDK; they do not need a compiled plugin, CMake target or registration function.

## Document the processor

Write a class docstring with `## Usage`, `## Example` and any limits. Include
a concrete input and expected output in hex. Use `description=` on the
decorator and properties for short hints. Replace old `help=` arguments.
Use `documentation=` for longer property notes. A decorator body supplied
with `documentation=` or `documentation_file="Help/Node.md"` overrides the
docstring. Choose only one. Files require a file-backed module. Images must
be local PNG or JPEG files relative to the article.

The page already includes a diagram and parameters. Put `{{node.parameters}}`
alone between blank lines to move the list. Give `Input` and `Output` a `description=` and add
`{{node.inputs}}` or `{{node.outputs}}` to explain each port.
Use `{{node.configuration}}` to
show active defaults. Add `related=["native.hex-encoder"]` for a related
processor or `help_topic="processing.codeflow"` for a guide.

Run **Check** again after changing the article or an image. Apply the checked
revision, then select the operation and press **F1**. Help uses the snapshot
even if the original Markdown file is no longer available.

## Prepare the source and interpreter

Keep authored source outside disposable build output. Start with this layout:

```text
MyProcessors/
  Prefix.py
  helpers.py
  Verify.py
```

Select an existing compatible Python installation in **Tools / New Codeflow…**.
Use Separate process for published modules with declared catalog children. A virtual
environment can contain ordinary dependencies; creating or opening a workspace does
not install them. Check imports source and executes top-level code, so put ongoing
work in handlers or `start()`, not at module scope.

For offline checks, point `PYTHONPATH` at the directory containing the packaged
`termaster` folder: `<application>/plugin/PythonProcessor/bin/Python`. Use that same
SDK revision as the application. This affects the verification interpreter; the
isolated child host loads its own adjacent SDK. Dependencies must be installed in
the selected interpreter, rather than supplied through ambient `PYTHONPATH`.

## Write an ordinary handler

Save this complete module as `Prefix.py`. Configuration belongs in descriptors;
mutable counters and buffers belong on the instance. The input is a whole byte
packet, including NUL or an explicit empty packet.

```python
from termaster import Processor, Property, Input, Output, handles, processor

@processor(title="Prefix packets", group="Text", description="Prepend UTF-8 text")
class Codeflow(Processor):
    prefix = Property(str, default="RX: ", max_length=256, group="Format")
    incoming = Input()
    outgoing = Output()

    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.prefix.encode("utf-8") + data
```

A return batch is validated before publication. Return `None` to consume input
without output; return `b""` to publish an empty packet. Do not mix explicit calls
and a returned batch in the same invocation.

## Await output capacity

Use an asynchronous handler when work must yield. This complete alternative waits
for capacity between packets, preserving the distinction between an empty packet
and no output. It does not create a worker thread.

```python
import asyncio
from termaster import Processor, Input, Output, handles

class Codeflow(Processor):
    incoming = Input()
    outgoing = Output()

    @handles(incoming)
    async def process(self, data):
        await self.outgoing(b"")
        await asyncio.sleep(0)
        await self.outgoing(data)
```

Each output result can be awaited once. Discarding `WouldBlock` does not schedule
an automatic retry. Acceptance is queue admission, not physical device delivery.
Opposite input ports can run while a handler is suspended; preserve shared state
accordingly. A timeout does not undo a packet already admitted.

## Start a producer thread

Use `ctx.create_thread` for a cancellable blocking source. This synthetic example
sends one packet after successful activation and never touches a real device.
Only callable output is thread-safe among node operations. Other shared state
requires its own synchronization.

```python
from termaster import Processor, Input, Output, SendStatus, handles

class Codeflow(Processor):
    incoming = Input()
    outgoing = Output()

    def start(self):
        self.ctx.create_thread(self._produce)

    def _produce(self, stop):
        if stop.is_set():
            return
        result = self.outgoing(b"tick")
        if result.status == SendStatus.WouldBlock:
            raise RuntimeError("Producer queue full")

    @handles(incoming)
    def process(self, data):
        return None
```

A real read loop must observe the supplied stop event and unblock its reads.
Shutdown closes output admission, signals stop and joins owned workers before
cleanup completes. Do not detach a worker or use `stop()` to send final packets.
Worker exceptions are reported through owner-loop diagnostics.

## Test and debug offline

Place verification code in `Verify.py`, separately from the discoverable processor
class. The following is a verification script, not a processor module:

```text
from pathlib import Path
from termaster import PacketRunner

with PacketRunner(Path(__file__).with_name("Prefix.py")) as runner:
    assert runner.packet(b"\0\xff") == [(0, b"RX: \0\xff")]
    assert runner.packet(b"") == [(0, b"RX: ")]
```

Run the selected interpreter with `-B -P Verify.py` after configuring the SDK
location. Keep assertions enabled: do not use `-O`. PacketRunner executes trusted
source in an isolated helper. Its `inject(data, port)` and `receive()` methods
support duplex checks. PacketRunner resolves relative imports from the entry
module's directory. Keep `documentation_file` relative to that directory and
images relative to the Markdown file. For example, `Prefix.py` can use
`documentation_file="Help/Prefix.md"` when `Help` is a subdirectory next to `Prefix.py`.

Use `hold(port)` and `release(port)` to control output credits.
Opt-in `manual_clock=True` and `advance(seconds)` exercise sleeps and timeouts
without waiting for real time. Explicit child callbacks supplied through
`children={alias: callback}` are synthetic stand-ins, not native-plugin acceptance.

Test binary and empty input, several outputs, errors, split framing, bounded
expansion and cancellation. A successful import does not establish handler
correctness. Use `ctx.log` for concise lifecycle/error diagnostics; avoid logging
terminal payloads or secrets. In the editor, click traceback locations and inspect
HEX output, port indices and packet counts.

![Source editor, properties and execution controls](Images/SourceEditor-100.png)

## Publish and reuse the checked module

Set Class to `Codeflow`, or keep exactly one discoverable concrete Processor
subclass. **Check** refreshes metadata without publishing. **Test** runs a synthetic
instance. **Apply** checks, saves and publishes the reusable workspace definition;
its catalog ID is assigned independently of the mutable display name. Add that
catalog entry to Lineflow, configure each occurrence and apply the outer diagram.

For an inline Python Code occurrence, Save/Apply updates only the diagram draft.
It does not register a reusable workspace definition. Each occurrence has its own
instance configuration; imported module state can still be shared in Embedded.

![Inline source occurrence](Images/InlineSourceHeader-100.png)

## Organize and distribute supporting modules

Sibling imports use the private source package, for example
`from .helpers import decode`. Keep helper files beside the entry module. To move
source, include those helpers and separately provide required local dependency
wheels. Source snapshots and digests do not freeze imported helpers or installed
packages. A Python distribution is a dependency package, not automatic catalog
registration: select/check the entry source and Apply in each target workspace.

Use the selected interpreter's environment action to create a venv, then
**Install local packages…** for selected local distributions. Installation uses
`--no-index --no-deps`; supply dependencies separately. Check and test again after
changing an environment. Native extensions must match the interpreter ABI and
architecture. Save detects external edits; reconcile conflicts before publishing.

## Compose catalog children

Declare dependencies with `Node("native.hex-encoder", separator="")` and invoke
`await self.encoder.process(data)`. The alias is the class attribute name;
`with_ports=True` preserves child output indices. The complete bounded
[encoder and pacer recipe](help:processing.codeflow.children) shows this contract.
Published Separate process Codeflow resolves catalog children and retains their
plugin leases. Inline and Embedded modes reject declared children. Child settings
appear grouped by instance alias; two aliases remain independently configurable.

## Related topics

- [First processor](help:processing.codeflow.quickstart)
- [Property reference](help:processing.codeflow.properties)
- [Packets and handlers](help:processing.codeflow.packets)
- [Lifecycle and cancellation](help:processing.codeflow.lifecycle)
- [Execution and environments](help:processing.codeflow.execution)
- [Declared catalog children](help:processing.codeflow.children)
- [Troubleshooting](help:processing.codeflow.troubleshooting)
