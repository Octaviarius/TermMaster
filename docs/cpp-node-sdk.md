# Lineflow C++ node SDK

See the [node documentation contract](node-documentation.md) for
node articles, field notes, packaging and source upgrade instructions.

Start with the [runnable C++ and Python recipes](../examples/LineflowNodes/README.md).
The [roadmap](roadmap.md#lineflow-c-node-sdk) tracks delivery.
See the [verification record](#implementation-evidence) for supported modes
and measured performance limitations.
The [Python API](python-and-codecs.md) and its
[implementation](../src/PythonProcessor/Runtime/termaster/Sdk.py) define the
common authoring model. Protocol sketches below use application-specific helpers.

## One authoring model

Each C++ node owns its complete description in one public static function,
`static void describe(lf::NodeType<Self>& node)`. The fluent builder collects
metadata, input handlers, outputs, properties and child bindings. A plugin
lists its types with `registry.add<T>()`. Registration never constructs `T`.

Python keeps its class descriptors and decorators. Both languages produce
the same logical ports, configuration and packet behavior. Each input has
one ordinary or asynchronous handler. All ports are explicit. Method names
such as `rx` and `tx` carry no routing semantics.

| Python | C++20 | Meaning |
| --- | --- | --- |
| `class Prefix(Processor)` | `class Prefix final : public lf::Processor` | One instance per placement |
| `@processor(title=..., group=..., description=...)` | `node.id(...).name(...).group(...).description(...)` | Class metadata |
| `incoming = Input()` and `@handles(incoming)` | `node.input("incoming", &Self::process)` | Input and its handler |
| `outgoing = Output()` | `node.output("outgoing", &Self::outgoing)` | Named output bound to an `lf::Output` member |
| `@handles(incoming, output=outgoing)` | `node.input("incoming", &Self::process).returns(&Self::outgoing)` | Destination for returned packets |
| `prefix = Property(str, ...)` | `node.property("prefix", &Self::prefix).defaultValue(...)` | Setting inferred from the member type |
| `child = Node("id", ...)` | `node.child("child", &Self::child, "id")` | Configured child processor |
| `def` / `async def` | ordinary method / `lf::Task<T>` | Immediate or suspendable result |
| `self.output(data)` | `output(data)` | Immediate nonblocking attempt from a handler, task, timer or worker thread |
| `result = self.output(data)` | `auto result = output(data)` | Inspect the same attempt through `result.status` / `result.status()` |
| `await self.output(data)` | `co_await output(data)` | Wait for capacity only if the initial attempt was blocked |
| `self.ctx.create_thread(...)` | `ctx().createThread(...)` | Explicit, instance-owned producer thread |
| `self.ctx.create_task(...)` | `ctx().createTask(...)` | Independent, instance-owned work |
| `self.ctx.timer(...)` | `ctx().timer(...)` | Owned timer, optionally repeating |
| `await self.child.process(data)` | `co_await child.process(data)` | Bounded child invocation |
| `PacketRunner` / `BoundedFrameBuffer` | `lf::PacketRunner<T>` / `lf::BoundedFrameBuffer` | Testing and explicit framing |

The public namespace is `termaster::lineflow`. Examples alias it to `lf`.
The C++20 authoring API uses ordinary member pointers. No declaration macros,
source generators, reflection, string template parameters or constructor
registration are required. Stable string IDs match Python descriptor names
and survive C++ member renames. Callable ports require no Qt keyword changes.

### Same processor in both languages

```python
from termaster import Processor, Input, Output, Property, handles, processor

@processor(title="Add prefix", group="Text", description="Prepend text to each packet")
class Prefix(Processor):
    incoming = Input()
    outgoing = Output()
    prefix = Property(str, default="RX: ", max_length=256, title="Prefix", group="Format")

    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.prefix.encode("utf-8") + data
```

```cpp
#include <Termaster/Lineflow.h>

namespace lf = termaster::lineflow;

class Prefix final : public lf::Processor
{
    using Self = Prefix;

public:
    static void describe(lf::NodeType<Self>& node)
    {
        node.id("example.prefix")
            .name("Add prefix")
            .description("Prepend text to each packet")
            .group("Text")
            .icon("text-prefix");

        node.input("incoming", &Self::process).returns(&Self::outgoing);
        node.output("outgoing", &Self::outgoing);

        node.property("prefix", &Self::prefix)
            .title("Prefix")
            .group("Format")
            .defaultValue("RX: ")
            .maxLength(256);
    }

private:
    lf::Output outgoing;
    QString prefix;

    QByteArray process(QByteArray data)
    {
        return prefix.toUtf8() + data;
    }
};
```

### Declaration and binding

1. `registry.add<T>()` creates a local `NodeType<T>` builder and calls
   `T::describe(node)` once per type per registration attempt. The function
   is deterministic and synchronous. It performs no I/O, creates no worker
   and has no access to an instance. Never retain the builder or its views.
2. `id` and `name` must both be present and nonempty. The stable
   catalog ID must be unique. The display name maps to the catalog title.
   Optional `description`, `group`, `icon`, `version`, `author`, `help` and
   `keywords` belong to the class. Store the icon key and presentation data
   in copied metadata. Resolve icons in the UI with a fallback. A node version
   is independent of the plugin version and schema envelope version.
3. Node setters return the node builder. `input`, `output`, `property` and
   `child` return builders scoped to that declaration. Infer types from
   pointers to accessible members, including unambiguous inherited members.
   A class may bind its private members. Reject foreign receivers, unsupported
   field types and invalid handler signatures at compile time. Base declarations
   can be contributed explicitly by a shared builder helper before local ones.
4. Finalize after `describe` returns so references can precede their targets.
   Reject duplicate local IDs, repeated member bindings, unbound return
   destinations, invalid shapes, invalid defaults and unresolved conditions
   before publication. Report the node ID and offending field or port.
5. Freeze the validated result. Publish copied catalog metadata, port labels,
   defaults, schema and child references using the existing
   [processor registry](processing-core.md#plugin-lifetime). Keep the typed
   binding plan and factory private under the plugin lease. Catalog browsing,
   form generation and validation never invoke the node constructor.
6. Only the live factory constructs `T`, once per occurrence. Validate the
   effective configuration first. Assign settings and bind outputs, children
   and handler dispatch to that instance before `start()`. Keep its address
   stable. Dispatch by resolved port index without reflection or per-packet
   string lookup. On failure release partial bindings before reporting failure.

## Ports and routing

| Builder call | Local ID | Display title | Flow | Index |
| --- | --- | --- | --- | --- |
| `node.input("from_device", &Self::receive)` | from_device | Device | `lf::Flow::Rx` | 0 |
| `node.input("from_terminal", &Self::transmit)` | from_terminal | Terminal | `lf::Flow::Tx` | 1 |
| `node.output("to_terminal", &Self::to_terminal)` | to_terminal | Terminal | `lf::Flow::Rx` | 0 |
| `node.output("to_device", &Self::to_device)` | to_device | Device | `lf::Flow::Tx` | 1 |

Chain `.title(...)` and `.flow(...)` as in the [duplex example](#paired-request-and-ack).

- The explicit string is the descriptor ID. Require unique member IDs
  within a class. A title may change without changing an ID or a wire.
  When absent, apply the Python title derivation. Validate the final names
  against the [native port rules](processing-core.md#port-labels-and-node-orientation).
- Support the same shapes as Python. A 1×1 node has index 0 on each side.
  Its placement selects the lane. A 2×2 node requires exactly one `rx` and
  one `tx` **on each side**. Sort each side by flow even if declared in
  reverse order. Reject missing, repeated or unknown paired flows.
- Preserve index-based saved connections. Flipping swaps both pairs at the
  occurrence boundary exactly once for returns, explicit sends and background
  traffic. Keep one shared instance and the original local port IDs.
- `node.input(id, handler)` binds the method directly. No input data member
  is needed. A handler takes one owned `QByteArray`. A stateless lambda with
  the same packet signature may be used for a simple transform.
  `.returns(&Self::outgoing)` selects the registered output for returned bytes,
  including cross-direction responses. Omit it for explicit output or a drop.
  Validate the return type after unwrapping `lf::Task<T>`. Reject missing or
  duplicate handlers and references to outputs outside the node.
- Ports carry whole `bytes` / `QByteArray` values including NUL. No implicit
  encoding, delimiter, coalescing or splitting. A transport read can contain
  a partial frame or several frames. Use a configured framer or the bounded
  buffer helper when protocol framing is required.
- The low-level native catalog retains its existing general port counts.
  A 1×3 router requires a separate change to **both** authoring SDKs and
  Lineflow topology. Reject it in this SDK until that change is specified.

## Properties and children

Generate the [settings form](settings-forms.md) and effective runtime
configuration from the same declarations. Emit the version 1
`termaster.settings-schema` envelope and Draft 7 content, including stable
keys, groups, defaults, required fields and editor annotations. Validate
the default configuration during registration and every effective
configuration before constructing a live node. No file I/O in descriptors.

| Python | C++ | Shared rule |
| --- | --- | --- |
| `bool`, `int`, `float` | `bool`, `int` or `qint64`, `double` | Strict types, finite values and exact numeric bounds intersected with the member range |
| `str`, `Path` | `QString`, `lf::Path` | Unicode code point lengths and execution-directory path resolution |
| `Enum` | `enum class` with an explicit value table | Stable serialized choices independent of translated labels |
| `default`, `read_only`, `max_length` | `.defaultValue(...)`, `.readOnly(...)`, `.maxLength(...)` | Validated defaults and editor restrictions |
| `minimum`, `maximum`, `step`, `choices` | `.range(min, max)`, `.step(...)`, `.choices(...)` | Validation and editor hints |
| `title`, `group`, `description`, `order`, `widget` | Chain the same methods | Group and order fields within the form |
| `when=mode.is_("fixed")` | `.when(&Self::mode, "fixed")` | Equality against one unconditional finite selector |

Infer the property type from `node.property(id, &Self::member)`. Ordinary
members such as `QString prefix` and `int delay` are sufficient. Require a
valid default in the descriptor. A member initializer cannot supply catalog
metadata. An optional `lf::Property<T>` binding exposes the same value through
`value()` with read-only access. Both forms use one configuration snapshot.
The SDK assigns values before activation. Treat plain fields as read-only
while running, including from producer threads. Configuration edits replace
the prepared instance. Live writes and change notifications are outside this
contract.

`node.group(...)` selects the palette category. `node.property(...).group(...)`
selects a settings section. Emit `x-group` and `x-order`, preserving declaration
order for ties. Ungrouped fields appear under Settings. Place editor options
such as `.suffix(" ms")` in `x-widget-options`. Resolve conditions by member
identity without reading a live value. Require at least two string choices
and a valid choice for each condition. Preserve unknown document keys with
the owner. Report invalid direct parameters by key.

Python `encoder = Node("native.hex-encoder", separator="")` corresponds to an
`lf::Node encoder` member declared through
`node.child("encoder", &Self::encoder, "native.hex-encoder").configuration({{"separator", ""}})`.
Resolve it during preparation within the same registry scope.
Check availability, cycles, depth, instance limits and plugin leases. Give each
occurrence its own state. `process(data, port)` defaults to port 0 and yields ordered payloads.
The typed `processWithPorts(data, port)` form corresponds to Python
`with_ports=True` and retains port indices. Propagate child errors, cancellation
and output bounds. Independent child traffic must follow a defined host route
or fail preparation with a diagnostic. Never silently attach it to the last call.

### Child properties on the panel

Every composite automatically exposes all settings fields of every child.
Group them by **instance name** in the Properties panel. Use the occurrence
name in visual Lineflow, the local child name in C++ and the `Node` attribute
name in Python. Two instances of the same type, such as `rxEncoder` and
`txEncoder`, each have their own section and independent values.

Reuse the [existing occurrence layout](terminal-processing.md#hierarchical-occurrence-properties)
for nested compositions. Keep each child's own groups, editors, conditions
and read-only rules within its section. A configured value supplies the
baseline for that instance and leaves the field exposed. Build the panel
from descriptors without constructing nodes. Partial exposure and controls
for selecting individual fields are outside this scope.

## Packet results

| Python result | C++ result | Effect |
| --- | --- | --- |
| `bytes`, `bytearray`, `memoryview` | `QByteArray` | One packet, including a zero-length packet |
| `None` | `void` or empty `std::optional<QByteArray>` | No returned packet |
| `list[bytes]` or tuple | `QList<QByteArray>` | Zero or more packets in order |
| Exception | Caught exception or SDK failure | One failed invocation with a bounded, owned reason |

Each return type also works inside `lf::Task<T>`. A return-capable handler
declares a destination with `.returns(...)` or `@handles(..., output=...)`.
Validate returned packets as a batch after successful handler completion.
An exception discards that batch. Use this form when validation must precede
publication.

## Unified output call

Every declared output has one explicit operation, `output(data)` in C++ and
`self.output(data)` in Python. The name is the actual port name. The same
binding supports ordinary calls, result inspection and awaiting. No mode
flag, extra registration or separate publication method is needed.

| Context | C++20 | Python |
| --- | --- | --- |
| Synchronous handler | `terminal(data)` | `self.terminal(data)` |
| Producer thread | `this->device(data)` | `self.device(data)` |
| Check pressure | `auto r = device(data);` | `r = self.device(data)` |
| Coroutine | `co_await device(data);` | `await self.device(data)` |

`Output::operator()` and the bound Python `Output.__call__` immediately
attempt to enqueue one complete packet. Python implements the call as a
regular method returning an awaitable `SendResult`. A bare call must work
without an event loop on the caller's thread. C++ returns a move-only
`lf::SendResult`. Reading the result or awaiting it never repeats the call.

| Initial `SendStatus` | `result.status()` in C++ / `result.status` in Python | Awaiting the result |
| --- | --- | --- |
| `Accepted` | The bounded output queue owns the packet | Complete immediately without suspension or another enqueue |
| `WouldBlock` | No capacity and no insertion | Wait for capacity, then enqueue once or fail |
| `Closed` | The route or generation is closed | Fail immediately without retry |

The initial status is a snapshot. A successful await yields `Accepted`.
Admission is local to the same bounded SDK output queue for both forms.
It does not confirm downstream processing, device delivery or a protocol ACK.
Invalid ports, oversized packets and exhausted hard limits raise a concrete
error. Count temporary refusals separately from delivery errors. Callers that
cannot tolerate a refusal must inspect the status or await the result.

A handler's explicit calls belong to its request, port mapping and work
budget. They can reach downstream before the handler returns. A later
exception cannot retract them. Finish with `void` / `None`. Reject packet
returns after explicit output and reject a `SendResult` as a handler return
value. Owned tasks, timer callbacks and producer threads publish independent
traffic even if another handler is active. They never inherit its request.

The [Python SDK](python-and-codecs.md) and native SDK use callable outputs.
Use packet returns for staged results. A mixed result fails the invocation
without retracting the accepted prefix.

## Output from a producer thread

A node can start a real thread and call a named output without an active
input. `node.output("output", &Self::output)` binds one `lf::Output` member.
Python declares `output = Output()` and imports `SendStatus` from `termaster`.
The producer uses the same [nonblocking call](#unified-output-call) as a
synchronous handler. Awaiting a blocked result belongs on the owner loop.

### Same producer in both languages

The C++ node forwards input after a configurable delay and independently
publishes packets from a worker through the same port. The Python fragment
shows its worker counterpart. The source supplies a cancellable blocking
`readPacket(stop)` / `read_packet(stop)`. End of input is distinct from an
empty packet. This example treats overflow as a failure. A lossy source may
explicitly count dropped packets instead.

```cpp
#include <Termaster/Lineflow.h>
#include <chrono>
#include <stdexcept>
#include <stop_token>

namespace lf = termaster::lineflow;

class Channel final : public lf::Processor
{
    using Self = Channel;

public:
    static void describe(lf::NodeType<Self>& node)
    {
        node.id("example.channel")
            .name("Channel")
            .description("Forwards data and sends background packets")
            .group("Communication");

        node.input("input", &Self::process);
        node.output("output", &Self::output);

        node.property("delay", &Self::delay)
            .title("Delay")
            .group("Timing")
            .defaultValue(100)
            .range(0, 5000)
            .suffix(" ms");
    }

    void start()
    {
        ctx().createThread([this](std::stop_token stop) {
            while (!stop.stop_requested()) {
                const auto data = readPacket(stop);
                if (!data)
                    return;

                const auto result = this->output(*data);
                if (result.status() == lf::SendStatus::Closed)
                    return;
                if (result.status() == lf::SendStatus::WouldBlock)
                    throw std::runtime_error("Producer queue full");
            }
        });
    }

private:
    lf::Output output;
    int delay = 0;

    lf::Task<void> process(QByteArray data)
    {
        co_await lf::sleep(std::chrono::milliseconds(delay));
        co_await output(data);
    }
};
```

```python
output = Output()

def start(self):
    self.ctx.create_thread(self._produce)

def _produce(self, stop):
    while not stop.is_set():
        data = read_packet(stop)
        if data is None:
            return

        result = self.output(data)
        if result.status == SendStatus.Closed:
            return
        if result.status == SendStatus.WouldBlock:
            raise RuntimeError("Producer queue full")
```

### Admission and shutdown

- A refused call neither consumes the caller's packet nor schedules a retry.
  A producer can react to `WouldBlock` by pausing its source, reporting an
  error or recording a deliberate drop. Never spin on refusal.
- Reserve per-instance byte and packet capacity before copying. Use
  `maxBytes` and `maxChunks` across all producer ports, including reservations.
  Snapshot mutable or borrowed buffers before returning, including Python
  `memoryview` and C++ `QByteArray::fromRawData`. Preserve NUL and empty packets.
  Serialize admission with closure. Preserve FIFO by successful insertion per
  port across producers. Coalesce wakeups and close the drain/rearm race.
- Only the owner drains the queue, under `eventBudget`. Apply normal port
  mapping and independent traffic limits. When downstream blocks, retain the
  head packet until capacity returns. Allow other ports to progress. Bound
  all intermediate queues. Report permanent route errors through the host.
  Keep notification callbacks, user code and joins outside the queue lock.
- In C++ post a context-bound wakeup to the processor thread. In Python
  use a thread-safe wakeup on the owning loop for Separate process and
  Embedded. Never invoke `publishOutput`, write protocol frames, access an
  asyncio queue or touch a QObject directly from the producer. Only the
  callable output is thread-safe among node operations. Synchronize any
  shared application state separately.
- `createThread` / `create_thread` registers a bounded, instance-owned worker.
  A worker registered in `start` begins after successful activation. Supply
  a stop token / `threading.Event` and report uncaught worker failures once
  on the owner. Existing library callback threads can use the same output
  while the node is alive. Unsubscribe and drain them before releasing the
  node. Never retain a raw `this` in a detached thread.
- Close admission before signalling stop. Invalidate queued wakeups, discard
  remaining packets of the retired generation and unblock producer reads.
  Join workers without blocking the owner loop or holding the Python GIL
  across a native wait. Only then acknowledge quiescence and release node,
  interpreter resources and plugin leases. Pin noncooperative in-process
  workers with their resources and report the timeout. A replacement instance
  cannot receive stale output.

## Asynchronous transmission

Each [output call](#unified-output-call) first attempts immediate admission.
In `co_await output(data)` and `await self.output(data)`, the await applies
to the result of that very attempt. A handler can send a request before
waiting for a reply on the other lane.

- Only awaiting a `WouldBlock` result registers a waiter. Recheck capacity
  and generation atomically with registration to avoid lost wakeups. If space
  returned between the call and the await, admit without sleeping.
- A blocked result retains one owned snapshot and a generation-bound route,
  never a borrowed packet or raw node pointer. Account retained chunks and
  bytes separately from admitted packets. Bound retained results even before
  the first await. Fail explicitly if the retention budget is exhausted.
- Discarding an unawaited result never submits work. Release its retained
  storage on disposal or retirement. Never rely on finalizers to trigger I/O.
  An accepted result needs no payload copy. Reject concurrent or repeated
  awaits of the same result and waits outside the originating live context.
- Queue insertion is the commitment point. Cancellation, timeout or closure
  before insertion removes the waiter and releases its budget. After insertion
  never replay the packet. Resume on the owning loop. Keep the opposite input
  and independent traffic runnable while one coroutine waits.

### Host contract

The [low-level output callbacks](processing-core.md#contract-and-ownership)
support `Callbacks::admit` for invocations and `setAdmissionHandler` for
independent traffic. Sinks return Accepted, WouldBlock or Closed. Blocked
sinks retain a one-shot wake callback. The sender rechecks capacity on wake.
Plain output callbacks accept synchronously. Registry wrappers, nested
Lineflow, ThreadedProcessor, ProcessingRouter and both Python execution modes
carry admission through the graph.

- Retain the request, port, generation and work budget across suspension.
  Early output stays in its invocation lineage. Independent output starts a
  fresh lineage. Complete an accepted root once its downstream work drains.
  Apply the existing cancellation exception to completion callbacks.
- Count queued and reserved chunks and bytes against `maxChunks` and
  `maxBytes`. Bound suspended senders and their owned bytes separately, with
  at most one pending packet per send and explicit per-instance ceilings.
  Reject excess before retaining data. Keep cumulative byte, emission and
  `maxSteps` limits including empty packets. Bound child depth and instances.
- Serialize handler, worker and coroutine submissions per output. Preserve
  FIFO by insertion, serving registered waiters fairly before newer attempts.
  An unawaited refusal holds no queue position. Never bypass blocked downstream
  work with a later packet. Draining the admitted queue uses host capacity
  feedback independently of the caller's initial admission status.
- Release capacity on dequeue or retirement. Wake eligible waiters fairly
  within `eventBudget`. No polling, recursive resume or holding a reservation across
  an unrelated await. Leave the opposite lane and control messages runnable.
- A Qt queued call or Python pipe write alone gives no credit. Reserve capacity
  before posting across threads. Correlate separate-process admissions by
  generation and send ID. Bound requests, replies and payloads. Retire each
  reservation exactly once on acceptance, refusal, cancellation or disconnect.
  Define the race at queue insertion. If acknowledgement is lost, fail the
  route with unknown delivery status and never replay the packet.
- Deploy the Python host and runner together using protocol 2. Rebuild all
  hosted plugins with HostedPlugin 17.0 and processor metadata API 4.
  Persisted wire indices are unchanged.

## Lifecycle and ownership

Use the [processing worker](terminal-worker-execution.md) and its event loop.
Ordinary handlers complete inline without a coroutine frame. An `lf::Task<T>`
is move-only. The SDK owns each scheduled frame, catches exceptions at the
adapter boundary and resumes on the owner thread. Only an explicit request
starts a producer thread. Keep nested event loops, blocking waits and widget
access off the processing worker.

1. Registration and validation run without a node instance. Bind the
   prepared instance, child routes and output handlers before calling optional
   `start()` once. Both `start()` and `stop()` may be synchronous or asynchronous.
   Keep external input gated until startup succeeds. Service child and control
   work during startup. Unwind a failed start without admitting input.
2. Keep one active handler per input, FIFO. Rx and Tx may interleave at awaits
   on the same instance. `ctx.currentpacket` / `ctx().currentPacket()` exposes
   immutable request, port and owned data only in that invocation. Preserve it
   across suspension. Never retain a view into a caller's packet.
3. `ctx.create_task` / `ctx().createTask` starts tracked work without inheriting
   a packet. `ctx.timer` / `ctx().timer` accepts a positive finite delay and
   optional repeat. Await each callback before repeating. Use monotonic time,
   Python seconds and C++ chrono durations. Mirror `asyncio.sleep`, `Event`
   and `wait_for` with `lf::sleep`, `lf::Event` and `lf::waitFor`.
   Bound tasks and timers. Report task failures through `ctx.log` / `ctx().log`
   with bounded diagnostics. Route fatal lifecycle errors to the host.
4. On stop, close admission, expose `ctx.cancelled` / `ctx().cancelled()`,
   invalidate stale callbacks and cancel waits, sends, timers, tasks and child
   calls. Drain owned work and run cleanup once. No new output during teardown.
   Acknowledge every cancellation caller after quiescence. Keep state, frames
   and plugin leases alive through destruction. A deadline reports a stuck
   native plugin and keeps it pinned until safe retirement.

For example, these `start` bodies schedule a heartbeat every five seconds.
The context owns and cancels the timer. The callback explicitly awaits the
output call so that a full queue delays the next heartbeat in both languages.

| Step | Python | C++ with chrono literals |
| --- | --- | --- |
| Schedule | `self.ctx.timer(5, self.heartbeat, repeat=True)` | `ctx().timer(5s, [this] { return heartbeat(); }, true);` |
| Callback | `async def heartbeat(self): await self.to_device(b"PING")` | `lf::Task<void> heartbeat() { co_await to_device("PING"); }` |

### Paired request and ACK

The following protocol sketches assume a framer upstream. The protocol supplies
`encode_request` / `encodeRequest` and `ack_id` / `ackId`. The decoder returns
an optional ID, absent for ordinary data. `next_id` / `nextId` allocates a
fresh ID that cannot collide with late replies. One active Tx handler needs
only one pending slot. Arm the event before sending so a fast ACK is retained.
Start the reply timeout after admission. Consume stale and duplicate ACKs.
Timeout fails the invocation. No implicit retransmission.

```python
import asyncio
from termaster import Processor, Input, Output, handles, processor

@processor(title="ACK channel", group="Protocol")
class AckChannel(Processor):
    from_device = Input(title="Device", flow="rx")
    from_terminal = Input(title="Terminal", flow="tx")
    to_terminal = Output(title="Terminal", flow="rx")
    to_device = Output(title="Device", flow="tx")

    def start(self):
        self._ack = asyncio.Event()
        self._pending = None

    @handles(from_terminal)
    async def transmit(self, data):
        self._ack.clear()
        self._pending = next_id()
        try:
            await self.to_device(encode_request(self._pending, data))
            await asyncio.wait_for(self._ack.wait(), 2.0)
        finally:
            self._pending = None

    @handles(from_device, output=to_terminal)
    def receive(self, data):
        reply = ack_id(data)
        if reply is None:
            return data
        if reply == self._pending:
            self._ack.set()
```

```cpp
#include <Termaster/Lineflow.h>
#include <QScopeGuard>

namespace lf = termaster::lineflow;
using namespace std::chrono_literals;

class AckChannel final : public lf::Processor
{
    using Self = AckChannel;

public:
    static void describe(lf::NodeType<Self>& node)
    {
        node.id("example.ack")
            .name("ACK channel")
            .group("Protocol");

        node.input("from_device", &Self::receive)
            .title("Device")
            .flow(lf::Flow::Rx)
            .returns(&Self::to_terminal);
        node.input("from_terminal", &Self::transmit)
            .title("Terminal")
            .flow(lf::Flow::Tx);

        node.output("to_terminal", &Self::to_terminal)
            .title("Terminal")
            .flow(lf::Flow::Rx);
        node.output("to_device", &Self::to_device)
            .title("Device")
            .flow(lf::Flow::Tx);
    }

    void start()
    {
        _ack.clear();
        _pending.reset();
    }

private:
    lf::Output to_terminal;
    lf::Output to_device;
    lf::Event _ack;
    std::optional<quint64> _pending;

    lf::Task<void> transmit(QByteArray data)
    {
        _ack.clear();
        _pending = nextId();
        const auto reset = qScopeGuard([this] { _pending.reset(); });

        co_await to_device(encodeRequest(*_pending, data));
        co_await lf::waitFor(_ack.wait(), 2s);
    }

    std::optional<QByteArray> receive(QByteArray data)
    {
        const auto reply = ackId(data);
        if (!reply)
            return data;

        if (reply == _pending)
            _ack.set();

        return std::nullopt;
    }
};
```

## Packaging and verification

Each type owns its catalog metadata. The plugin lists only types. For
example, `Nodes.cpp` can contain the classes above, their source and protocol
helpers, and this function.

```cpp
void registerNodes(lf::Registry& registry)
{
    registry.add<Prefix>();
    registry.add<Channel>();
    registry.add<AckChannel>();
}
```

```cmake
termaster_add_nodes(MyProcessors
    ID "sample.processors"
    TITLE "Example processors"
    VERSION "1.0.0"
    SOURCES
        Nodes.cpp
)
```

Build a trusted hosted plugin with C++20, Qt and `Termaster::PluginApi`
using the [plugin infrastructure](plugins.md). The CMake helper compiles a
shared SDK adapter into the target. It calls `registerNodes` once per startup
with a registry scoped to the current plugin. CMake metadata describes the
package. Each node ID, name and group comes exclusively from `describe`.
Register in call order. Additional translation units can contribute ordinary
functions called from `registerNodes`. No scanning or generation of node
source, implicit static registration or author-written Qt glue is required.
Roll back the entire package on duplicate IDs or invalid descriptors.
Native nodes require compilation and share the host's privileges.

Use a constructor counter to verify zero instances during registration,
catalog browsing, invalid configuration and form generation. Create two
occurrences with distinct settings and outputs. Verify exactly two
constructions and independent state. Race a worker submission against an
awaited call on the same output. Run each language against the same cases.
Check immediate acceptance without suspension, ignored refusal without retry,
capacity returning before and after waiter registration, a second await,
cancellation on both sides of insertion and closure during a wait. Count
actual queue insertions and check released budgets, FIFO and stale delivery.

Run matching fixtures with `PacketRunner` in both languages. Use Python
`inject` and `receive` for duplex scenarios. Compare normalized
descriptors, schemas, input and output indices, exact bytes, independent
traffic, errors and completion order. Use a controllable clock, synthetic
bounded routes and concurrent injection by port for async tests. Check
both Python execution modes for common features. Python declared children
remain limited to [published separate-process definitions](../src/PythonProcessor/Help/Children.md).
Record supported modes per fixture. A missing capability is never a passing test.

## Implementation evidence

**SDK-1.** The [packet fixtures](../tools/tests/Python/SdkConformance.json)
freeze pre-change Python behavior. [Catalog metadata](../tools/tests/Processing/ProcessorCatalogBaseline.json)
covers 28 Core and two Python entries. Release ProcessorCatalogTests,
PythonSdkTests and PythonSdkConformanceTests passed. The [baseline](benchmarks/LineflowSdkBaseline.json)
records 54 synthetic dispatch cases on Windows x64, Qt 6.12.0 and MSVC 2022.
Reproduce with CodeflowEmbeddedProfile and RunComparison.py using
`--dispatch --iterations 500 --timeout 120` and three rotated process orders.
The single direct native 1 KiB case measured 0.0072 ms p50 and 0.0095 ms p95.
These are host-specific measurements. For PERF-53 flag a repeatable increase
above 15% in median p95 or a throughput loss above 15% relative to matched
baseline cases for investigation. Report unmatched paths independently.

**SDK-2.** The exported `<Termaster/Lineflow.h>` now supports class metadata,
typed synchronous handlers and port validation without node construction.
Release LineflowSdkTests passed. The standalone SdkCompile project built
the positive MSVC control and rejected all seven invalid signature or target
cases. Property generation, instantiation and async dispatch follow separately.

**SDK-3.** Builder properties generate Draft 7 settings documents and a
typed assignment plan. Release LineflowPropertyTests and LineflowSdkTests
passed. Offscreen form inspection verified Format and Settings sections,
the selector, checkbox, numeric inputs and path editor. Tests cover draft
preservation on selector changes, invalid defaults, separate values, string
enum tables, Unicode length and relative path resolution.

SDK-4. The typed factory validates configuration before construction and owns independent state. Release LineflowRuntimeTests and LineflowFixtureTests pass for packet boundaries, empty and multiple results, immediate output, failed batches, cancellation, reentry and a flipped duplex occurrence in ProcessorRegistry. The initial synchronous sink drains inline. Capacity feedback and awaited admission are tracked in FLOW-53, FLOW-54 and SDK-9.

SDK-5. Built examples/LineflowNodes with Ninja, MSVC and the standalone Release PluginApi package. LineflowPluginTests loaded that DLL through PluginManager, rejected duplicate registration, opened the generated form without constructing a node, ran two differently configured occurrences on binary data, then retired the graph and unloaded the DLL. ProcessorTutorialTests also passed.

**SDK-6.** Processor activation runs after route installation. The worker waits for readiness, including nested graphs, and retains the existing five-second startup bound. Metadata API 4 and HostedPlugin 16 require a rebuild. Ten Release suites passed, including delayed readiness, independent startup output, failed nested startup, cancellation and worker replacement.

**SDK-7.** Move-only Task supports nested waits, coroutine handlers and suspended start and stop. ManualClock drives deterministic deadlines in tests. Seven Release suites passed, including duplex interleaving, restoration of owned packet context, expiration, failure after suspension and cancellation during startup and input.

**SDK-8.** Detached tasks and timers share a bounded per-instance budget. They run without packet context. Repeating callbacks wait for prior work to finish. Release tests verify detached failures, late wakeups, repeated cancellation and plugin retirement across two generations. The background, coroutine and hosted plugin suites passed three consecutive runs with actual removal of the unloaded test DLL.

**SDK-8.1.** Added bounded producer submission and stop-aware owned workers. Embedded uses an explicit queued wakeup from Python, with the adapter pointer invalidated under the GIL. Release LineflowProducerTests, CodeflowTests, EmbeddedTests, PythonSdkTests, PythonProducerTests and PythonSdkConformanceTests passed. Cases cover concurrent reservations, cancellation while blocked, flipped independent output, borrowed buffer mutation, empty packets and both Python modes without input. Admission at this stage is local only.

**FLOW-53.** HostedPlugin 17 adds owner-thread Processor::Admit callbacks. OutputQueue accounts queued and retained bytes and chunks separately, including empty packets. Wakeups recheck capacity and preserve insertion order on each output. Five Release suites passed for lossless wakeup, bounded retention, cancellation, blocked lanes, legacy callbacks and plugin loading. The intermediate HostedPlugin 16 interface was internal to this feature branch.

**FLOW-54.** Native submissions share the bounded OutputQueue. The registry, nested and flipped Lineflow, worker facade and terminal router forward admission and wakeups. Eleven Release suites passed. Direct, nested and threaded cases retained blocked Rx output, completed Tx and delivered Rx in order exactly once after notification. The legacy input WouldBlock retry remains independent of the output credit path.

**SDK-9.** C++ and Python outputs support immediate and awaitable admission. The separate host and runner exchange protocol 2 send IDs and acknowledgements. Embedded preserves bounded pending sends until the owner acknowledges delivery. Ten Release suites passed including native pressure, delayed process acknowledgement, worker and coroutine FIFO, repeated waits, cancellation, binary packet fixtures and help examples. Python plugins and package consumers must use the matching host and SDK.

**SDK-10.** LineflowAckTests and both pairedAckLifecycle modes passed. Synthetic peers accepted an immediate response during Tx publication, preserved ordinary Rx, ignored stale and unrelated IDs and timed out without retry. Native cancellation also suppressed a stale downstream wake.

**SDK-11.** Native and Separate process fixtures call a delimiter framer and two independently configured HEX aliases. Recursive preparation preserves leases, bounds and instance overrides. Unsolicited child output is rejected. Native calls impose a five-second deadline and reject a busy input. The editor and terminal panels project child groups by alias. Release tests cover split and coalesced packets, child properties, limits and draft isolation. An offscreen capture verified the two sections. Embedded and inline child calls remain unsupported.

**SDK-12.** The standalone Release consumer passed the positive and seven negative binding checks and the runner tests for split CRLF, coalescing, binary length, overflow reset, a child framer, capacity and duplex time. Include `Termaster/Core/Processing/Lineflow/PacketRunner.h` and `BoundedFrameBuffer.h` explicitly. Python PacketRunner accepts `manual_clock=True`, `children` callbacks, `inject`, `receive`, `advance(seconds)` and per-port `hold`/`release`. Clock control is confined to the test process. Python SDK, producer and conformance checks and host tests passed.

**NODE-1.** Prepared SDK batches publish transactionally under the original owner. Full settings documents can retain conditional editors and supply per-instance configuration binding. Release catalog snapshots, late duplicate rollback, a mixed SDK and native graph, properties, runtime and admission passed.

**NODE-2.** Bypass, Duplex Bypass, Stub and Gate now use SDK handlers. Runtime releases the input before completion and guards synchronous callback deletion. Seven Release suites passed including binary and empty data, discard, reentry, independent lanes and the unchanged catalog.

**NODE-3.** Timestamp now declares a typed handler. Fixed UTC input at 1234 ms produced the expected date, Unix milliseconds, index and embedded NUL payload with one clock sample. Timestamp, property and catalog tests passed.

**NODE-4.** HEX uses shared single and duplex bindings with independent byte algorithms. Plain synchronous callbacks permit cross-port reentry. A fail-stop codec propagates the first error to both active invocations. Eight Release suites passed including split nibbles, cancellation, reentry, malformed HEX and flipped round trips of all six families.

**NODE-5.** Base64 uses the same direct, inverse and duplex binding. Five Release suites passed including both alphabets, wrapping, padding and whitespace, malformed packets, flipped round trips, schema groups and editor drafts.

**NODE-6.** Pacer now awaits output and sleeps against the SDK clock. Tests verified exact 0/100/200 ms output including a blocked NUL, cancellation during a delay, callback destruction and rate limits. All nine Release suites passed.

**NODE-7.** Delimiter and pattern handlers return atomic frame lists. Timed Framer uses one idle watchdog and a lifetime output even when an arriving packet detects a missed deadline. Seven Release suites passed, including a manual gap, cancellation, new-instance isolation, bounded partial matches and multi-frame packets.

**NODE-8.** Length direction bindings preserve fixed and canonical variable-width fields. Split headers and partial payloads are rejected as incomplete whole packets before allocating by the announced length. Four Release suites passed including both byte orders, flipped lanes and editor variants.

**NODE-9.** Checksum wrap, unwrap and duplex declarations share the SDK settings projections. Catalog, forms, family and checksum tests passed, including published vectors, custom tables, invalid packets and flipped lanes.

**NODE-10.** The byte stuffing decoder exposes a bounded atomic packet batch to SDK single and paired ports. Four Release suites passed including every split point, escaped bytes, empty frames, output limits, invalid escapes, cancellation and duplex reversal.

**NODE-11.** Compression descriptors reuse the existing bounded compression and decompression implementations. Four Release suites passed including wrapper selection, corrupt streams, expansion limits, cancellation and repeated inverse round trips. Removed the superseded family registration table.

**NODE-12.** Tap declares its template, queue and main handler through the SDK. Private graph activation gates startup and cancellation waits for quiescence. Seven Release suites passed including delayed readiness, failed startup, late callbacks, branch overflow, discarded output, private overrides and editor refactoring.

**NODE-13.** Both inline Python shapes use the provider binding of NodeType. Codeflow still owns execution and source inspection. Four explicit template cases passed without skips for process and embedded, unary and paired. Five Release suites passed including catalog identity, editing, host execution and plugin unloading.

**NODE-14.** The tutorial and all ten native vectors now use the SDK. Standalone Release builds of both DLLs passed the host lifecycle and packet probes. Python replay passed the original ten examples and added empty, split, binary and concurrent duplex cases. The shipped templates already use typed returns and passed both modes in NODE-13.

**NODE-15.** The frozen 28 Core and two Python descriptor snapshots and ten Release suites passed. Editor and terminal tests cover repeated aliases, nested overrides, isolated field reset, reload and independent execution. Property resolution rejects unknown aliases. The unused SynchronousProcessor header and exports were retired. Low-level algorithms with active callers and their regression tests remain.

**SDK-13.** The conformance runs used Windows x64, MSVC 2022 and Qt 6.12.0. Enable
`TERMASTER_BUILD_PROCESSING_TESTS`, `TERMASTER_BUILD_PYTHON_PLUGIN` and
`TERMASTER_EMBEDDED_PYTHON`. For the additional Release-only EmbeddedTests
enable `TERMASTER_BUILD_EMBEDDED_PYTHON_PROTOTYPE`. With a deployed Qt runtime
set `QT_PLUGIN_PATH` to the matching Qt plugins directory for offscreen tests.
Use `ctest --test-dir <build> --output-on-failure` after building.

| Coverage | Result |
| --- | --- |
| [Shared cases](../tools/tests/Python/SdkConformance.json) through Codeflow | All eight cases in each Python mode in Debug and Release, including binary data, errors following output and exact completion order |
| Native fixtures | Seven packet cases, normalized ports, schema fields, defaults and two invalid declarations. The invalid return type is a compile-time error |
| [External consumer](../tools/tests/Processing/SdkCompile/CMakeLists.txt) | One positive control, seven expected compile failures and the packet runner passed in both configurations |
| Debug selection | 19 suites including cancellation, producer retirement, plugin unload, failed activation, queue pressure and ACK |
| Full configured Release | 90 suites passed, including editor and routing regressions |

The original threaded bypass regression exposed a redundant copy at the
SDK output boundary. Retention now shares owned Qt storage and detaches
borrowed or oversized backing allocations. Foreign producers still snapshot
before returning. Python child RPC is available only in published separate-
process definitions. Test peers were synthetic.

**PERF-53.** The [dispatch report](benchmarks/LineflowSdkResults.json) contains 90
synthetic cases and all ten [standalone examples](../tools/benchmarks/AuditLineflow/README.md)
per language. Windows x64, MSVC 2022 and Qt 6.12.0 match SDK-1. Compare
one or two stages at 16, 64, 1024 and 65536 bytes, plus a 1024-byte duplex
case, directly and through ThreadedProcessor. Each instance uses the default
1 MiB and 1024 packet limits. The coroutine passes bytes through without an
artificial sleep. Each reported row uses the first three-process median.
A second three-process series checks reproducibility. The peak covers the
maximum accepted and unfinished input payload at the facade in both series.
Internal buffers, transport and rendering are outside this metric.

One direct 1 KiB Lineflow stage, with startup through the first empty result
and cancellation through acknowledgement measured separately, gave the
following results. The embedded interpreter initialization is shared and
reported separately in the JSON.

| Path | p50 &micro;s | p95 &micro;s | MiB/s | Peak bytes | Start ms | Cancel ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Low-level control | 6.9 | 7.3 | 76.10 | 1024 | 0.225 | 0.0034 |
| SDK sync | 8.1 | 10.7 | 63.70 | 1024 | 0.316 | 0.0142 |
| SDK coroutine | 8.5 | 12.0 | 58.75 | 1024 | 0.274 | 0.0075 |
| Python embedded | 100.8 | 139.3 | 8.36 | 1024 | 4.864 | 0.3200 |
| Python separate process | 392.9 | 635.1 | 2.21 | 1024 | 154.479 | 0.3921 |

The first run exposed an extra cooperative tick for a single Python
acknowledgement. Direct awaiting removed the extra tick. A single returned
packet can now carry completion, with the native receiver retaining the
request until admission. The Python queue still reserves bytes until credit
returns. Blocked, repeated and stale wakeups are covered in both modes.
Python input bindings are resolved once per instance. Lineflow now shares
ordinary owned payloads across stages.

**Open performance finding.** Of 54 matched cases, 21 crossed the SDK-1
threshold for the same metric in both series. These include two direct
two-stage SDK sync cases, nine embedded cases and ten separate-process cases.
The threshold flags p95 growth above 15% or packet rate loss above 15%.
The Python paths retain per-output accounting, acknowledgement and wake
processing. Separate processes also exchange a credit frame. Attribution
of the remaining costs needs profiling. No performance parity is claimed.
Low-level and coroutine controls have no historical comparison.

To reproduce, build CodeflowEmbeddedProfile in Release with the prototype
option above, then produce Native.json and Python.json following the example
README. From the repository root with Qt on PATH, run the following.

```powershell
$tools = "tools/benchmarks/CodeflowEmbedded"
$exe = "$b/benchmarks/CodeflowEmbedded/CodeflowEmbeddedProfile.exe"
foreach ($id in 1,2) {
    python -B "$tools/RunComparison.py" $exe --dispatch --sdk --iterations 500 --timeout 120 --output "build/Sdk$id.json"
}
python -B "$tools/SummarizeSdk.py" build/Sdk1.json build/Sdk2.json build/Native.json build/Python.json build/Summary.json
```

**HELP-7.** The [paired recipes](../examples/LineflowNodes/README.md) cover
Prefix, a producer thread, duplex ACK and a declared HEX child. Two new
external Release builds used only Qt and the exported PluginApi. The normal
DLL passed producer, ACK, child and unload checks. The instrumented DLL
also passed the Prefix, duplicate registration and timer retirement checks.
Four Python recipes passed against the packaged runtime. The published
Python child also ran against the real native encoder. The final configured
Release suite passed 91/91 and the selected Debug suite passed 20/20.
The repeatable PERF-53 findings remain open.
