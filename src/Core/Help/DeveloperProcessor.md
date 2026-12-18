# First custom processor

The complete, compiled example is in `examples/ProcessorPlugin/`.

## Understand the sample

It registers
`sample.prefix`, a one-input/one-output processor that prepends UTF-8 text to each
owned byte packet. It preserves binary payloads, including NUL, and emits one
packet for empty input. It performs no device or network I/O.

## Choose a C++ or Python example

`examples/LineflowNodes/` contains four paired recipes. Start with Prefix for
ordinary returns, Producer for output from an owned thread, Ack for paired
inputs with a timeout, and Child for calling the native HEX encoder. The Python
child requires a published Separate process definition. Child settings appear
under the local instance name in Properties.

## Send packets and handle capacity

Call the bound output directly. Inspect `result.status()` in C++ or
`result.status` in Python before dropping or retrying a refused packet.
In an asynchronous handler use `co_await output(data)` or
`await self.output(data)` to wait for capacity. Accepted means queued locally.
Device delivery and protocol acknowledgements are separate events.
Use trusted code only. Both native and Python code can access user resources
and may run with administrator privileges when Termaster is elevated.

## Implement the public contract

Include `<Termaster/Lineflow.h>` and derive the node from
`termaster::lineflow::Processor`. The static `describe` method binds an input
handler to its output and publishes metadata without constructing an instance.

```cpp
node.id("sample.prefix").name("Prefix packet (example)").group("Examples").help("example.prefix");
node.input("input", &PrefixProcessor::_process).title("Packet").returns(&PrefixProcessor::_output);
node.output("output", &PrefixProcessor::_output).title("Prefixed packet");
```

The example binds the embedded YAML document with `settingsSchema`. The
configuration callback converts the prefix to UTF-8 once per instance and
calls `ctx().setInputLimit(limits.maxBytes - prefix.size())` after checking
the byte budget. This reserves expansion space before acceptance. The handler
receives a complete QByteArray and returns one packet, including for empty input.
It leaves payload bytes untouched.

The SDK owns acceptance, output admission, completion and cancellation.
A busy input returns WouldBlock. Cancelling from an output callback suppresses
completion and acknowledges after the active call unwinds. Keep the instance
alive until cancellation acknowledges.

## Add settings and register the type

`Resources/Prefix.yaml` is the actual embedded settings descriptor:

```yaml
version: 1
type: termaster.settings-schema
description: Prefix processor example settings
content:
  $schema: http://json-schema.org/draft-07/schema#
  type: object
  properties:
    prefix:
      type: string
      title: Prefix
      description: UTF-8 text prepended to every complete input byte packet.
      default: "[sample] "
      maxLength: 256
      x-settings-path: prefix
      x-widget: stringLineEdit
      x-order: 1
```

Terminal Lineflow properties display schema fields below their occurrence.
Use slash-separated `x-group` labels for nested presentation groups:

```yaml
properties:
  payloadSize:
    type: integer
    default: 16
    title: Payload size
    x-group: CustomProto/MoreData
    x-settings-path: payloadSize
```

Slash-separated field titles can add further presentation sections. Grouping and
labels leave field keys and `x-settings-path` bindings unchanged. The host reads
registered schema metadata, without constructing a processor or inspecting its
private C++ fields. Collapsing sections retains drafts and reset state; object
and array fields retain their YAML/custom editors.

The host validates the descriptor. The example also validates direct factory
calls. The plugin manager injects PluginHost before startup. Register the type
once from the plugin's startup method.

```cpp
termaster::lineflow::Registry registry;
registry.add<PrefixProcessor>();
_host->registerProcessorType(registry.types().first());
```

## Stop and unload the plugin

Registration errors fail startup. Shutdown calls
`_host->unregisterProcessorType("sample.prefix", error)` and returns false on
refusal, retaining registration state for a retry. Prepared factories and live
instances pin native code; release them before unload. The host also checks
these leases before invoking shutdown.

## Package contextual help

`src/PrefixPlugin.json` embeds `"help":"help/ProcessorTutorial.qch"`. The versioned
`Help/manifest.json` associates `example.prefix` with `Prefix.md`. The help
compiler packages the authored page and navigation into `ProcessorTutorial.qch`
beside the library under `help/`. Markdown and JSON remain build inputs. The host can discover this documentation while the
plugin is disabled; viewing help does not start the plugin. `editor.helpTopic`
associates the registered processor with that page.

## Build the sample

The sample uses only Qt and the exported SDK, with no private Core headers or
second static Core inside the plugin. Its CMake entry point uses the same helper
as application modules:

```cmake
find_package(TermasterPluginApi CONFIG REQUIRED)
termaster_add_plugin(ProcessorTutorialPlugin
    OUTPUT_ROOT "${CMAKE_CURRENT_BINARY_DIR}/tutorial-plugin"
    SOURCES
        src/PrefixProcessor.cpp
        src/PrefixProcessor.h
        src/PrefixPlugin.cpp
        src/PrefixPlugin.h
        src/PrefixPlugin.json
        Resources/ProcessorTutorial.qrc
)
set_target_properties(ProcessorTutorialPlugin PROPERTIES AUTORCC ON)
termaster_compile_help(
    TARGET ProcessorTutorialHelp
    NAMESPACE org.termaster.example.prefix
    OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/tutorial-plugin/ProcessorTutorialPlugin/${TERMASTER_PLUGIN_LIBRARY_DIR}/help/ProcessorTutorial.qch"
    MANIFESTS "${CMAKE_CURRENT_SOURCE_DIR}/Help/manifest.json"
    SCHEMAS "example.prefix=${CMAKE_CURRENT_SOURCE_DIR}/Resources/Prefix.yaml"
)
add_dependencies(ProcessorTutorialPlugin ProcessorTutorialHelp)
```

From the repository root, in a matching MSVC x64 developer PowerShell with Qt,
CMake and Ninja on PATH (see the repository's development environment guide):

```powershell
cmake --preset Desktop_Qt_6_12_0_MSVC2022_64bit-Debug -DTERMASTER_BUILD_HELP_TESTS=ON
cmake --build --preset Desktop_Qt_6_12_0_MSVC2022_64bit-Debug --target ProcessorTutorialTests
ctest --test-dir build/Desktop_Qt_6_12_0_MSVC2022_64bit-Debug -R '^ProcessorTutorialTests$' --output-on-failure
```

The helper emits `tutorial-plugin/ProcessorTutorialPlugin/` under the sample's
binary directory, containing `bin` (Windows DLL), `lib/cmake` and `include`.
This sample exports no extra public classes, so its include directory is empty.
On Unix-like platforms the library and its adjacent compiled `help` directory are under
`lib`. The sample is deliberately outside the application's normal plugin root.

## Build against an exported SDK

To compile it independently against a previously configured SDK, use the same
compiler, Qt, architecture and configuration as the application:

```powershell
$sdk = (Resolve-Path build/Desktop_Qt_6_12_0_MSVC2022_64bit-Debug/plugin/PluginApi).Path
cmake -S examples/ProcessorPlugin -B build/ProcessorTutorialExternal -G Ninja `
    -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_PREFIX_PATH=$sdk;$env:TERMASTER_QT_ROOT"
cmake --build build/ProcessorTutorialExternal --target ProcessorTutorialPlugin
```

Standalone builds create the plugin; the Core-backed integration executable is
available in the repository build. The helper does not bundle Qt or compiler
runtimes.

## Discover and exercise it

For interactive use, copy the sample library and its adjacent compiled `help/` directory
into an isolated application's configured plugin directory. Enable **Prefix
processor tutorial** in the plugin manager. In Lineflow, add **Examples / Prefix
packet (example)** and edit **Prefix** in its generated settings form. Select the
node and press **F1**. Open the linked guide to read the packaged example.
That guide is available only when the tutorial plugin's Help package is installed.
Avoid changing the normal plugin directory just to run the automatic check.

## Run the integration check

`tests/ProcessorTutorialTests.cpp` loads the compiled library through the real
`PluginManager`, first disabled and then enabled, using temporary settings and
a minimal non-widget host. It exercises the registration and factory path:

```cpp
auto processor = manager.processors().create("sample.prefix", {}, {}, &error);
processor->accept({QByteArray("A\0B", 3), 0}, {
    [](Processor::Chunk output) { /* bytes: "[sample] A\0B", length 12 */ },
    [](QString error) { /* empty error means completion */ }
});
processor->cancel([] { /* no owned work or future callbacks remain */ });
```

The test checks defaults, overrides, NUL and empty packets, expansion bounds,
reentrant cancellation and unload refusal while instances or prepared factories
remain live. It uses synthetic packets and never opens a device.

## Further processor shapes

Stateful or asynchronous processors must bound retained packets, preserve packet
ownership, post worker results through context-bound delivery to their QObject
thread, and acknowledge cancellation only after workers and pending callbacks
stop. Lifetime output handlers are for traffic unrelated to an accepted call.

For paired families, keep common, direct and inverse descriptors with the family
owner. Assemble each unary choice's common and selected-direction schema before
opening forms; do not instantiate the unused direction or its editors. Codec
choices include common fields once and both directional groups. This small
prefix example intentionally exposes only a unary native choice.

## Related topics

- [Build native Lineflow nodes](help:developer.nodesdk)
