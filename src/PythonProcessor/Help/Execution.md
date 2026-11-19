# Execution modes, environments and imports

Choose Execution in the right inspector. Mode persists with source as process
(default) or explicit embedded. Check/Test use that mode without silent fallback.
Editing a draft does not replace a running graph until ordinary Apply/restart.

| Capability | Separate process | Embedded (experimental) |
| --- | --- | --- |
| Interpreter | Selected existing executable or venv | Configured base CPython installation only |
| Isolation | External helper; independent diagrams have separate helpers | Interpreter/GIL/module cache shared inside Termaster |
| Instance state | Independent per occurrence | Independent; imported modules shared |
| Declared Node RPC | Published workspace Codeflow only | Unsupported |
| Forced deadlines | Startup, invocation and stop grace | None; fields disabled with saved values retained |
| Crash containment | Helper boundary | Native/Python crash can affect application |
| Cancellation | Cooperative, then process deadline/cleanup | Cooperative code required |
| General memory quota | Not provided | Not provided |

One instantiated Process diagram owns a helper shared by its Python occurrences;
it cannot mix interpreter environments. A timeout in the shared helper faults the
diagram. Terminal transport remains separately owned. Embedded is lazy and optional;
missing helper/build/runtime support reports an error while Process remains usable.
Python is not redistributed by this feature.

## Imports and locations

Standard-library modules and installed compatible Python/native packages work;
there is no module allowlist. Process starts isolated (-I): do not depend on ambient
PYTHONPATH or user-site injection. Select the interpreter containing required
packages; native ABI/architecture must match.

Relative source references resolve against the workspace directory. Path properties
resolve against the execution directory. Use a Path property for resources instead
of assuming the working directory. External source is digest-checked. Imported
helpers and dynamic reads are not immutable source snapshots.

Entry source loads in private per-revision package namespaces. Sibling helpers
can be imported using this non-standalone file layout:

```text
workspace/
  main.py       # from .helpers import decode
  helpers.py    # def decode(data): return data
```

Private relative imports prevent unrelated entry packages from aliasing helpers.
They do not isolate standard-library/third-party module state in a shared interpreter.
Embedded also caches entry modules by source revision.

## Environments and local distributions

The environment action runs the selected interpreter's `-m venv`, then selects
Scripts/python.exe on Windows or bin/python elsewhere. Use Process. Embedded
rejects venvs/other installations and requires the configured base interpreter.

**Install local packages…** runs `-m pip install --no-index --no-deps --` through
the selected interpreter with explicitly selected local wheel/archive files.
Dependencies must already exist or be supplied separately. No automatic registry
download or environment creation occurs on workspace opening. Building/importing
packages executes ordinary code with user permissions: this is not a sandbox.

## Bounds

Source is limited to 2 MiB UTF-8, protocol header to 4 MiB and checked description
to 1 MiB. Default processing limits are 1 MiB output and 1,024 chunks per invocation;
caller-supplied limits apply. Process startup, invocation and stop grace are clamped
to 20–30,000 ms. Queues, diagnostics and unsolicited output are bounded. These
limits do not prevent an arbitrarily growing Python list: bound persistent buffers.

See [lifecycle](help:processing.codeflow.lifecycle) before using Embedded for blocking work.
