# Build native Lineflow nodes

Create a C++20 node, test its packets and package it as a hosted plugin using
`<Termaster/Lineflow.h>`. The working recipes are in `examples/LineflowNodes/`.
Only Qt and the exported plugin SDK are needed by an external project.

## Choose a recipe

| Catalog ID | Palette entry | Input and result |
| --- | --- | --- |
| `example.prefix` | Text / Add prefix | Bytes `41 00 42` become `52 58 3A 20 41 00 42` with the default prefix. |
| `example.producer` | Examples / One tick | Startup publishes one independent ASCII `tick` from an owned thread. |
| `example.ack` | Protocol / Request and ACK | Tx `hello` publishes `REQ:hello`; Rx `ACK:hello` completes the waiting request. |
| `example.child` | Examples / HEX through a child | Bytes `00 FF AA` become ASCII `00FFAA` through a declared encoder. |

Each placement owns a separate instance. Registration, catalog browsing and
settings forms read descriptors without constructing the node. Native code
runs with the application's privileges; load trusted plugins only.

## Create a project

Create an empty folder containing `CMakeLists.txt`, `Nodes.cpp` and
`NodeTests.cpp`. Use the same compiler, architecture, Qt version and build
configuration as the application. Do not link a private static Core into the DLL.

The following `CMakeLists.txt` builds a plugin and a standalone packet check:

```cmake
cmake_minimum_required(VERSION 3.24)
project(MyProcessors LANGUAGES CXX)
find_package(TermasterPluginApi REQUIRED CONFIG)

termaster_add_nodes(MyProcessors
    ID "tutorial.processors"
    TITLE "Tutorial processors"
    VERSION "1.0.0"
    SOURCES
        Nodes.cpp
)

enable_testing()
add_executable(NodeTests
    NodeTests.cpp
)
target_compile_features(NodeTests PRIVATE cxx_std_20)
target_link_libraries(NodeTests PRIVATE Termaster::PluginApi)
add_test(NAME NodeTests COMMAND NodeTests)
```

The helper supplies the Qt plugin adapter. No node declaration macros, generated
node source or static constructor registration are needed. Package ID and
version describe the library; node IDs and names come from each class.

## Describe a packet transform

Put this complete starting node in `Nodes.cpp`. It matches the Prefix recipe:

```cpp
#include <Termaster/Lineflow.h>
namespace lf = termaster::lineflow;

class Prefix final : public lf::Processor
{
public:
    static void describe(lf::NodeType<Prefix>& node)
    {
        node.id("example.prefix")
            .name("Add prefix")
            .description("Prepend text to each packet")
            .documentation("## Usage\n\nLabel packets before forwarding.\n\n## Example\n\nWith RX: and a space, 41 becomes 52 58 3A 20 41.")
            .group("Text")
            .icon("text-prefix");
        node.input("incoming", &Prefix::process).returns(&Prefix::_outgoing);
        node.output("outgoing", &Prefix::_outgoing);
        node.property("prefix", &Prefix::_prefix)
            .title("Prefix").group("Format").defaultValue("RX: ").maxLength(256)
            .description("UTF-8 text inserted before the payload.")
            .documentation("An empty prefix preserves every byte.");
    }

private:
    lf::Output _outgoing;
    QString _prefix;

    QByteArray process(QByteArray data)
    {
        return _prefix.toUtf8() + data;
    }
};

void registerNodes(lf::Registry& registry)
{
    registry.add<Prefix>();
}
```

`incoming` and `outgoing` are stable descriptor IDs. They remain unchanged if a
C++ method or field is renamed. `returns` binds the returned packet to its output
and may precede the output declaration. Private handlers and members are valid.
Use unique catalog IDs when installing this project alongside the shipped recipe.

The handler receives a whole owned byte packet. Empty input is still one packet;
NUL and invalid UTF-8 bytes in the payload remain bytes. Only the configured text
prefix crosses the UTF-8 encoding boundary. A transport read is not necessarily a
message: place an explicit Framer upstream when messages span reads.

## Write the F1 article

Use `.description()` for a short hint and `.documentation()` for Markdown on
the node or an individual property. Replace old property `.help(text)` calls
with `.description(text)`. Node `.help(topicId)` still links to a guide.
Use `.related({"native.hex-encoder"})` for other catalog entries.

For a separate article, replace the node body with
`.documentationFile("Help/Prefix.md")`. Add `DOCUMENTATION Help/Prefix.md`
to `termaster_add_nodes` alongside `SOURCES`. List any local PNG or JPEG files
there too. Keep image paths relative to the article. Rebuild and deploy the
plugin directory together. Open the operation with **F1** to verify it.

## Add settings

The property declaration generates the settings descriptor, default and editor
binding from the same member. Set Prefix in the Format section of the selected
occurrence's Properties. Apply commits the draft; Reset restores inheritance.

| Declaration | Member | Purpose |
| --- | --- | --- |
| `.defaultValue("RX: ")` | `QString` | A checked string default. |
| `.maxLength(256)` | `QString` | Maximum string length. Runtime byte limits still apply to UTF-8 expansion. |
| `.defaultValue(10).range(1, 100).step(1)` | `int` | Bounded integer setting. |
| `.defaultValue(true)` | `bool` | Checkbox setting. |
| `.defaultValue(0.5).range(0.0, 1.0)` | `double` | Bounded numeric setting. |
| `.defaultValue("fixed").choices({"fixed", "other"})` | `QString` | Finite selector. |
| `.when(&Self::mode, "fixed")` | Conditional property | Show the property for one declared selector value. |

Declare the selector before conditional properties and give every setting a
valid default. Property groups organize the form; they do not change setting
keys. `settingsSchema` is available for an existing complete YAML schema, as
shown in the [custom processor tutorial](help:developer.processor).

The test node below groups its editors under **Format** and **Settings**. Use the same group ID on related fields to keep them together. The labels identify the editors while the keys identify saved values.

![Generated property editors for a test node](Images/NodeProperties.png)

## Verify packets before deployment

Put the following in `NodeTests.cpp`. Including `Nodes.cpp` makes its class
available to this small standalone test executable; do not also add `Nodes.cpp`
to the executable's source list.

```cpp
#include "Nodes.cpp"
#include <Termaster/Core/Processing/Lineflow/PacketRunner.h>
#include <QCoreApplication>
#include <stdexcept>

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    lf::PacketRunner<Prefix> runner({{"prefix", ">"}});
    if (!runner.ready()) throw std::runtime_error("node did not become ready");
    if (runner.inject(QByteArray("A\0B", 3)) != ::Processor::AcceptResult::Accepted)
        throw std::runtime_error("packet was not accepted");
    runner.drain();
    const auto packets = runner.take();
    if (packets.size() != 1 || packets.front().port != 0
        || packets.front().bytes != QByteArray(">A\0B", 4)
        || runner.pending() != 0 || !runner.errors().isEmpty())
        throw std::runtime_error("packet result differs");
    runner.close();
    runner.drain();
}
```

Use `advance(std::chrono::milliseconds(...))` for deterministic SDK timers and
`setCapacity(0)` to hold output. Increase capacity, then drain the event loop to
observe admission resuming. `take()` releases captured packet capacity. Test
empty packets, invalid settings, repeated instances and cancellation as well as
the successful path. Keep checks active in Release; ordinary `assert` may be disabled.

## Build against an exported SDK

On Windows, start in the Termaster repository root in the matching developer
PowerShell. The following uses an already configured Release application tree;
replace the sample folder with the new project folder if necessary.

```powershell
. .\.vscode\ExportEnvironment.ps1
$b = "build/Desktop_Qt_6_12_0_MSVC2022_64bit-Release"
$sdk = (Resolve-Path "$b/plugin/PluginApi").Path
cmake -G Ninja -S C:/Work/MyProcessors -B C:/Work/MyProcessorsBuild `
    -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$sdk;$env:TERMASTER_QT_ROOT"
cmake --build C:/Work/MyProcessorsBuild
ctest --test-dir C:/Work/MyProcessorsBuild --output-on-failure
```

The configured application tree exports `TermasterPluginApi`; reconfigure that
tree after SDK header changes. The example helper emits
`plugin/MyProcessors/bin/MyProcessors.dll` on Windows and the library under
`plugin/MyProcessors/lib` on Unix-like systems. It does not bundle Qt or compiler
runtimes. Rebuild plugins when the matching host SDK ABI changes.

For the shipped recipes, configure `examples/LineflowNodes` with
`LINEFLOW_TEST_PROBE=OFF` for normal use. Probe builds add test instrumentation.
The repository's `LineflowPluginTests` exercises loading, settings, worker
retirement and unload through the real plugin manager.

## Wait for capacity in an asynchronous handler

An ordinary return publishes one packet. Supported results also include
`std::optional<QByteArray>` for pass-or-drop, `QList<QByteArray>` for multiple
packets, and `void` for explicit output or a drop. Their `lf::Task<...>` forms
allow suspension. Use one output style within each invocation:

```cpp
lf::Task<void> send(QByteArray data)
{
    co_await _output(data);
    co_await lf::sleep(std::chrono::milliseconds(10));
}
```

Bind this handler without `returns`. Explicit output followed by returned packets
fails the invocation. Packets already admitted before a later exception remain
observable. A wait for capacity is not proof of device delivery.

| `result.status()` | Meaning | Next action |
| --- | --- | --- |
| `Accepted` | The packet entered the local processing path. | Do not resend it. |
| `WouldBlock` | No packet was inserted. | Await that result in a task, or handle refusal explicitly. |
| `Closed` | The output is no longer available. | Stop producing. |

## Produce from an owned thread

The Producer recipe starts work through the context after successful activation:

```cpp
void start()
{
    ctx().createThread([this](std::stop_token stop) {
        if (stop.stop_requested()) return;
        const auto result = _output(QByteArray("tick"));
        if (result.status() == lf::SendStatus::WouldBlock)
            throw std::runtime_error("Tick output has no capacity");
    });
}
```

The example makes one attempt and reports temporary refusal as a worker error.
For continuous producers, make reads interruptible, check the stop token and
choose an explicit policy for refusal. Do not busy-spin, touch widgets or detach
threads holding node members. The runtime stops and joins owned work before
acknowledging cancellation. Keep configuration read-only while a producer uses it.

## Match a reply without blocking the other lane

The ACK recipe is a 2x2 node: each input and output declares one `Flow::Rx` and
one `Flow::Tx`. Declare both flows explicitly; source order does not determine
their indices. Duplex flipping changes occurrence routing, not local port IDs.

The Tx handler arms a manual-reset event before sending:

```cpp
lf::Task<void> transmit(QByteArray data)
{
    using namespace std::chrono_literals;
    _ack.clear();
    _expected = QByteArray("ACK:") + data;
    const auto reset = qScopeGuard([this] { _expected.reset(); });
    co_await _device(QByteArray("REQ:") + data);
    co_await lf::waitFor(_ack.wait(), 2s);
}
```

Rx returns ordinary packets unchanged, consumes ACK frames and sets the event
only for the exact expected bytes. Timeout starts after admission; no implicit
retransmission occurs. A fast ACK remains set before the wait begins. Complete
frames require an upstream framer. Set host deadlines above the two-second reply
timeout. The recipe uses payload bytes as its correlation key: use unique request
IDs when late replies to identical requests could be mistaken for a new reply.

| Input | Output or completion |
| --- | --- |
| Tx `hello` | Tx `REQ:hello`; invocation remains pending. |
| Rx `status` while Tx waits | Rx `status`; Tx still waits. |
| Rx `ACK:hello` | ACK is consumed; matching Tx completes. |
| No matching ACK | Tx fails on timeout without resending. |

## Call a declared child

The Child recipe binds a local alias to the real native encoder:

```cpp
node.child("encoder", &ChildEncoder::_encoder, "native.hex-encoder")
    .configuration({{"letterCase", "upper"}, {"separator", ""}});
```

Its handler returns the child's packets through the parent's declared output:

```cpp
lf::Task<QList<QByteArray>> process(QByteArray data)
{
    co_return co_await _encoder.process(std::move(data));
}
```

`process` defaults to child input 0; `processWithPorts` also preserves output
port indices. The host resolves catalog IDs and checks availability, cycles,
depth and instance limits before execution. Child aliases have independent
configuration and state even when they reference the same type. Properties show
the `encoder` instance below its parent; nested child overrides stay under the
parent's `children` map. The host must provide `native.hex-encoder`.

For standalone PacketRunner tests, supply the third constructor argument: a map
from child alias to its factory. The runner does not discover the application's
native catalog. The shipped Python Child recipe requires a published Separate
process definition; inline and Embedded scripts do not provide child RPC.

## Deploy and use the plugin

1. Close active occurrences and release prepared factories before replacing a library.
2. Deploy the plugin with its adjacent resources into the isolated application's configured plugin directory. For the shipped recipes, place `Help/Prefix.md` in the `Help` subdirectory beside the library. A DLL alone works only for a plugin with no external resources.
3. Open the plugin manager and enable the package title, such as **Tutorial processors**.
4. Open Lineflow, add **Text / Add prefix**, and select the occurrence.
5. Edit Prefix under Format, apply the draft and select the diagram for terminal processing.
6. Exercise synthetic packets before connecting an actual device.

The helper calls `registerNodes` once per plugin startup. Add every class there;
merely compiling a class does not register it. The shipped file registers Prefix,
Producer, AckChannel and ChildEncoder. Invalid descriptors and duplicate IDs fail
registration. Inspect the plugin manager's concrete error before retrying.
Prepared factories, active calls and owned workers retain provider leases;
shutdown refusal means something still owns plugin code. Complete cancellation
and retirement before unloading.

## Avoid common failures

| Symptom | Check |
| --- | --- |
| Node absent from palette | Package enabled, class listed in `registerNodes`, unique node ID, and compatible topology. |
| Missing documentation at startup | Check the `DOCUMENTATION` list and deploy the article and images with their original relative paths. |
| Child unavailable | Referenced plugin/type loaded and registered before preparation. |
| Wrong direction | Explicit Rx/Tx on every paired port; inspect occurrence flipping. |
| Delayed or missing output | Local capacity, paused downstream work, packet framing and error diagnostics. |
| Input rejected | Raw input and expansion limits, port index and cancellation state. |
| Settings do not appear | Member bound with `property`, valid default and applicable conditional selector. |
| Unload refused | Live instances, prepared factories, suspended tasks or unfinished owned threads. |

## Related topics

- [First custom processor](help:developer.processor)
- [Lineflow editor](help:processing.lineflow)
- [Packet processing](help:processing)
- [Framing and extraction](help:processing.framing)
