# Lineflow node recipes

These four nodes use the [same authoring model](../../docs/cpp-node-sdk.md).
Each C++ class in [Nodes.cpp](Nodes.cpp) defines its ports and settings in
`describe`. Add the class to `registerNodes`. Python declares fields and
decorators on a single processor class per file.

| C++ catalog ID | Python source | Expected behavior |
| --- | --- | --- |
| `example.prefix` | [Prefix](Python/Prefix.py) | Prepend UTF-8 text to every packet, including an empty packet. Change Prefix under Format. |
| `example.producer` | [Producer](Python/Producer.py) | Publish one independent `tick` from an owned thread at startup. |
| `example.ack` | [Ack](Python/Ack.py) | Issue `REQ:hello` on Tx, pass normal Rx while waiting and consume `ACK:hello` within two seconds. |
| `example.child` | [Child](Python/Child.py) | Run `native.hex-encoder` under the alias `encoder`. Input bytes 00 FF AA yield ASCII `00FFAA`. |

## Build and run

Use Windows x64, MSVC 2022, Ninja, Qt 6.12 and Python 3.11 or newer.
Start in the repository root with a configured Release tree and the
processing tests and Python plugin enabled. The external CMake project
depends only on the exported package and Qt. A new output directory
keeps it independent of the application's build.

```powershell
. .\.vscode\ExportEnvironment.ps1
$b = "build/Desktop_Qt_6_12_0_MSVC2022_64bit-Release"
cmake --build $b --target LineflowPluginTests CodeflowTests PythonRuntime
$sdk = (Resolve-Path "$b/plugin/PluginApi").Path
$out = "build/LineflowRecipesON"
cmake -G Ninja -S examples/LineflowNodes -B $out -DCMAKE_BUILD_TYPE=Release -DLINEFLOW_TEST_PROBE=ON "-DCMAKE_PREFIX_PATH=$sdk;$env:TERMASTER_QT_ROOT"
cmake --build $out
$env:LINEFLOW_PLUGIN_PATH = (Resolve-Path "$out/plugin/LineflowNodes/bin/LineflowNodes.dll").Path
ctest --test-dir $b -R "^(LineflowPluginTests|CodeflowTests|PythonNodeRecipes)$" --output-on-failure
Remove-Item Env:LINEFLOW_PLUGIN_PATH
```

Set `LINEFLOW_TEST_PROBE=OFF` for normal builds. The extra test exports
instrument construction, duplicate registration and unload. Rebuild all
hosted plugins with the matching package (HostedPlugin 17, metadata API 4).
A plugin can use the same exported CMake helper from outside this checkout.

For the Python examples alone, run the following in the same shell.

```powershell
$env:PYTHONPATH = (Resolve-Path "$b/plugin/PythonProcessor/bin/Python").Path
python -B -P examples/LineflowNodes/Python/Verify.py
```

[Verify.py](Python/Verify.py) injects a synthetic child to inspect the alias,
port and configuration. The [host test](../../tools/tests/Processing/CodeflowTests.cpp)
`publishedChildExample` uses the real native encoder. In Termaster, publish
Child as a **Separate process** definition. Embedded and inline scripts lack
child RPC. Other examples work without child RPC. Embedded execution remains
experimental. Both Python modes and DLLs execute trusted code with application
privileges. A process boundary provides no security sandbox.

## Handling failures

- A direct call to a named output attempts local admission. Check
  `SendStatus` for temporary pressure or closure. Awaiting a refused
  result retries that packet once capacity returns. Accepted traffic
  can still fail downstream. Protocol replies require their own checks.
- The ACK example needs complete input frames and uses the payload as a
  correlation key. Use a unique request ID when identical requests may
  overlap with late replies. Set the host deadline above the ACK timeout.
- Keep producer reads interruptible and respect the stop token or event.
  A worker must finish before the plugin can unload. Do not touch widgets
  from that worker.
- Inspect registration errors in the plugin manager. Check the node ID,
  port mapping and property paths in the processor diagnostics. Use
  `ctx().log(...)` or `self.ctx.log(...)` for bounded diagnostic messages
  without payloads or credentials.

The [verification record](../../docs/cpp-node-sdk.md#implementation-evidence)
includes the shared packet matrix and repeatable performance exceptions.

## Deploy the node article

The Prefix declaration uses [Help/Prefix.md](Help/Prefix.md). The CMake
`DOCUMENTATION` list copies it into the plugin tree. Deploy the whole tree
including Help and bin. Select Add prefix and press F1 to see the usage
example beside the generated ports and settings. The Python recipes use
class docstrings captured during Check.
