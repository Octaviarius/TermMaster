# Standalone Lineflow packet examples

Use Windows x64, MSVC 2022, Ninja, CMake 3.24+, the Qt kit used to build
Termaster and Python 3.11+ with assertions enabled. Start in the repository
with a configured Release build. Prepare the public packages once.

```powershell
. .\.vscode\ExportEnvironment.ps1
$b = "build/Desktop_Qt_6_12_0_MSVC2022_64bit-Release"
cmake --build $b --target PythonRuntime
$sdk = (Resolve-Path "$b/plugin/PluginApi").Path
$env:PYTHONPATH = (Resolve-Path "$b/plugin/PythonProcessor/bin/Python").Path
Set-Location tools/benchmarks/AuditLineflow
```

For a standalone check, copy this directory and the two package directories
to a clean location. Point `$sdk` and `PYTHONPATH` at the copies and change to
the example directory. Keep Qt on PATH and set `TERMASTER_QT_ROOT` to its prefix.

```powershell
cmake -S . -B out -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$sdk;$env:TERMASTER_QT_ROOT"
cmake --build out
ctest --test-dir out --output-on-failure
& ./out/LineflowExamples.exe > out/Native.json
python -B -P RunPython.py > out/Python.json
```

Both programs check ten cases and print JSON. The timings use different
iteration counts and include different host overhead. Compare correctness
by case and benchmark each path separately.

## Python

Run trusted source from a regular Python interpreter. The runner launches
the packaged Codeflow host in a child process with the current user's privileges.

```python
from termaster import PacketRunner

with PacketRunner("Upper.py") as runner:
    assert runner.packet(b"abc") == [(0, b"ABC")]
```

Use one caller for the blocking packet helper. Pass a parameters dictionary at construction
and a zero-based port as the second packet argument. A packet returns ordered
output tuples or an empty list for a drop. Inspect `runner.logs` immediately
after the call. Handler failures raise ValueError. The timeout bounds the wait
for each response frame. Exit the context to shut down the child. For concurrent lanes, use `inject` and correlate `receive` events by request.
Use `hold(port)` and `release(port)` for downstream pressure. A runner can
provide synthetic children by alias. Full graph execution uses the host.

## Native plugin

[VectorPlugin.cpp](VectorPlugin.cpp) registers the factories using the exported
API. [LineflowExamples.cpp](LineflowExamples.cpp) uses QPluginLoader and a
small in-memory catalog to initialize the plugin and invoke each factory.
The build supplies the DLL path. Stop dispatch, cancel and await completion,
then destroy each instance before shutdown. Shutdown unregisters the factories.
Detach the host and catalog before unloading the DLL. The runner checks these
steps and exits with an error on failure. Full application discovery, settings
forms and transport integration are outside this fixture.

## Native SDK bindings

Include `<Termaster/Lineflow.h>`, derive from `termaster::lineflow::Processor`
and bind each handler with `node.input(...).returns(...)`. A list result
delivers one complete batch in order. An empty list drops the packet. A list
containing an empty QByteArray delivers one empty packet. Framing examples
use `BoundedFrameBuffer` and clear partial state on overflow. The SDK
handles admission, same-port reentry and cancellation during output.

## FLOW-50 · align example schemas and parameter validation

Parameters accepts a UTF-8 prefix with a default of `P:` and a limit of 256
Unicode code points. Python Property(max_length=256) generates maxLength and
checks the default and supplied string. Checksum accepts a boolean check
flag defaulting to false. The native example derives defaults and factory
checks from the property maps serialized into its schema. Unknown native
settings survive configuration round trips. Python rejects undeclared
handler arguments, so preserve unrelated settings in the enclosing document.

Standalone checks cover missing values, integer type mismatches, the Unicode
boundary and overflow. Existing CodeflowTests cover unknown outer settings.
