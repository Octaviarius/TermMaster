# Execution modes, environments and imports

Choose Execution in the right inspector. Mode persists with source as process
(default) or explicit embedded. **Check** always imports the module in a separate Python helper and validates
the descriptor for the selected mode. This also applies to the check during
**Apply**. **Test** runs a new instance in the selected execution mode.
A successful Check does not establish that the embedded runtime can start.
Editing a draft does not replace a running graph until ordinary Apply/restart.

## Mode capabilities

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

## Trust and recovery

Run only trusted code in either mode. **Check** imports the module and can
execute top-level code. Scripts, dependencies and native extensions have your
file and network permissions. A separate process contains a helper crash but
provides no security sandbox or memory quota. A native processor called through
Node runs in Termaster. Its own cancellation and cleanup must finish even after
the helper exits.

Use an unpublished copy of the [first processor](help:processing.codeflow.quickstart).
Keep its class, ports and decorator. Replace the entire process method body as
described below. Run **Check** and **Test** with UTF-8 input `hello` each time.

- **Separate process** — Set the invocation timeout to 150 ms. Use
  `import time`, `time.sleep(1)` and `return data` on separate indented lines.
  Expect a deadline error and no output. The shared diagram helper stops and
  its in-memory state is lost. Replace the body with `return data` and repeat
  Check and Test. A fresh helper should return one packet containing `hello`.
  Restore the previous timeout after the exercise.
- **Embedded** — Use `raise ValueError('bad packet')`. Expect a diagnostic
  containing `bad packet` and no output. Replace the body with `return data`
  and repeat Check and Test. Expect one packet containing `hello`. Recreating
  an instance does not clear shared imported modules.

For a live graph, correct the draft, apply it and restart the affected graph.
Check all occurrences sharing a failed helper before resuming. Verify external
side effects before retrying a packet. A timeout cannot undo completed writes.

Embedded has no forced termination. Handlers must yield, honor cancellation
and bound blocking calls. If a call stalls, stop new input and allow it to
return. A permanently stuck native call can prevent shutdown and require
restarting Termaster, risking unsaved work. Use Separate process for handlers
that need enforced deadlines.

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

## Related topics

- [Lifecycle](help:processing.codeflow.lifecycle) — Review before using Embedded for blocking work
