# SET-40. Runtime configuration service

## Requirements and acceptance

1. Keep the existing [document and overlay contract](settings.md) and
   [form drafts](settings-forms.md). Use one in-process Core service per live
   configuration context. App owns the root. Copies of an overlay share a cache.
   Workspace, session and terminal contexts inherit in that order. Writes and
   resets still target only the local Settings node.
2. Materialize top-level groups on demand. Share immutable inherited blocks.
   Merge only locally overridden groups, including nested maps. Preserve null,
   scalar barriers, lists, unknown keys and type changes. Opening a terminal
   must not clone the full effective settings tree.
3. Support dynamic paths, registered fast reads, inspection of local and
   inherited values and detached snapshots. Resolve plugin defaults and
   discriminator dependencies with the applicable type schema. Keep live
   handles on the owner thread. Workers receive value snapshots only.
4. After a successful in-memory patch, route changed paths relative to each
   source node. Refresh warmed groups synchronously, prune unchanged effective
   values and propagate unmasked siblings. A full reload or serialized adoption
   rechecks warmed groups. Failed mutations leave reads intact. Expired owners
   invalidate live reads. Unrelated session state must leave terminal blocks alone.
5. Coalesce effective changes to registered keys for observers. A callback
   sees a consistent batch, including after several form writes in one event
   loop turn. Disk durability remains a separate Settings/SaveQueue contract.
   Preserve explicit Apply, validation, conflict detection and connection intent.
   A cache refresh alone must never open a device.
6. Verify sharing, cold reads, overrides, reset, invalidation, batch delivery,
   reload, lifetime, scope replacement and schema isolation in Release. Compare
   repeat reads against the original overlay on an identical synthetic fixture.
   Report measurements separately from GUI latency. No real devices or network.

## Data flow

```mermaid
flowchart TD
    Defaults --> Application --> Workspace --> Session
    Session --> A[Terminal A]
    Session --> B[Terminal B]
    Documents[Settings nodes] -->|committed paths| Context[ConfigurationService per scope]
    Context -->|shared groups| Reads[Overlay and registered reads]
    Reads --> Snapshots[Schema-specific snapshots]
```

The cache covers runtime configuration. Catalogs, history, processing definitions
and connection state retain their own owners. Dialog virtualization and changes
to the persisted format are outside this work.

## Detailed redesign specification

### 1. Strategy and service boundaries

A complete per-terminal copy has O(keys × terminals) storage. Repeated parent
searches keep storage small but charge every read for depth and YAML access.
Use lazy, structurally shared groups and synchronous maintenance for active
readers. One service instance represents one scope. The existing SettingsOverlay
is its copyable public facade. Settings remains the sole document owner. The
service has no process-wide singleton, file watcher, backend or worker thread.

Defaults from App and explicit application settings form the root. Workspace
and Session add their settings nodes. Each terminal adds objects/<id>/settings
in the session document. Type schemas supply missing plugin defaults during
projection. Keep sparse overrides on disk. A reset removes the local value and
reveals the **current** inherited value. Inspect must distinguish absent, null,
inherited and explicit values even if two levels have equal values.

### 2. Group boundaries and resolution

Use the first path segment as the physical block boundary, independent of
presentation groups. For appearance/fontSize and appearance/fontFamily the
block is appearance. Scalars and sequences replace the parent. Two mappings
merge recursively. A scalar ancestor hides lower descendants and a later
mapping can replace that scalar without reviving older hidden values. A scoped
view preserves relative paths and existing path limits. Invalid and expired
views fail closed. Keep missing-key probes bounded independently of input.

### 3. Ownership and sharing

An untouched group has no materialized child block. A read of an inherited
group shares the parent's immutable payload. A local change creates at most
one new effective block for that group per local scope patch. Resetting the last override
restores sharing. Retain the old payload while a reader holds a snapshot.
Views borrow documents and share parent service lifetime. A parent has no
owning references to children. Release subscriptions on destruction and replace
the context when a workspace or session adopts a different document owner.

### 4. Cache and API

A group entry records its effective payload and monotonic effective revision.
Parent revisions can be checked on demand in a pull design. The selected
push design uses committed path events, so warm reads need no ancestor version
checks. A path registry binds frequently used keys to stable context-local
slots. Dynamic lookup remains available. A bound read must avoid YAML, string
splitting, hashing and schema validation. Reject foreign or expired handles.
Inspection returns the winning layer and inherited and local values. Snapshot
consumers receive Qt value types, with no references to widgets or plugin code.

### 5. Invalidation triggers

Settings publishes the changed paths once after accepting a patch, including
direct node writes. Load, rollback and replaceSerialized may replace the entire
tree. Failed validation and serialization, candidate preparation and sync alone
must not publish changes. Match segment boundaries so id and id2 are distinct.
Ancestor replacement, removal and invalid-to-valid transitions affect the
entire matching scope. A document can supply multiple scopes in one patch.
After the call returns every live read must reflect the complete result.

### 6. Propagation and observation

Deduplicate groups within a patch. Recompute warmed candidates, compare
presence, types and nested values, and stop propagation when the effective
result is unchanged. For example, changing a workspace font size from 14 to
16 must reach a terminal overriding only its font family. A terminal fixing
its size at 18 retains its block and receives no size event. A subsequent
reset exposes 16. A masked parent edit remains inspectable. Publish only
changed registered paths, coalesced once per event-loop turn after synchronous
maintenance. A change followed by rollback in that turn produces no net event.
Single-key and multi-page Apply use the same path. Existing persistence errors
and pending drafts stay visible to the caller.

### 7. Lazy versus active contexts

Active groups use push invalidation. Cold groups read the latest parent on
first use. Closed contexts keep no subscription once the last view is gone.
No cache is built for unopened sessions. Rendering and byte processing use
prepared local state. A worker can retain an earlier immutable snapshot until
its owner explicitly supplies a new one. Test a read immediately after a
write, before queued notifications, and a retained snapshot after destruction.

### 8. Storage and performance acceptance

For G groups, T terminals and K materialized local overrides, budget shared
parent payloads plus per-context references to requested groups and K merged
group payloads. Bound slots add storage proportional to registered interests.
Use synthetic fan-out at 1, 10, 100 and 1000 terminals. Count distinct group
payloads by identity and verify unrelated updates preserve identity. With
four accessed groups and one independently overridden group per terminal,
expect at most 4 + T distinct effective payloads including the parent.
Report structural counts separately from allocator bytes or process RSS.
The earlier 2000-key, 100-group estimate assumes uniform 64-byte values and
32-byte entries. It is an illustration, not a measured memory budget.

Measure five Release processes with 10,000 warm reads each through defaults,
application, workspace, session and terminal. Check the returned sum. Compare
median dynamic and bound costs to the pre-change baseline. Timing is diagnostic,
with correctness and sharing assertions enforced independently of host load.

### 9. Applicability and plugin lifecycle

Use the existing terminal type registration as schema authority. Resolve only
the requested type's fields and active variants. Common appearance and input
are available to all terminals. Serial, socket and console transport defaults
must remain isolated even when paths coincide. Avoid preallocating slots for
unrelated groups. Preserve unknown data in storage and the existing full
document contract for plugin callbacks. Keep schema validation at Apply and
before device opening. Test differing defaults for the same path, inactive
fields and destruction of a temporary schema. No live cache may pin an
unloaded plugin's factories.

## Implementation and use

Settings publishes accepted patches synchronously on the owner thread.
SettingsOverlay shares a ConfigurationService with its copies and prefixed
views. The service uses scope-root paths even when obtained from a prefixed
view. Use the view's own value() for relative reads. A key binds to one
context, so it cannot index another registry. Registered slots are retained
until context destruction. Bind stable application keys only. Use dynamic
lookup for arbitrary user paths.

```cpp
auto settings = session.settings();
auto& service = settings.configuration();
const auto size = service.bind("appearance/fontSize");
const auto current = size.get<double>(12);
const auto origin = service.inspect("appearance/fontSize");
const auto snapshot = service.group("appearance");
```

The registry uses direct weak slot handles instead of portable integer IDs.
A group has a local contribution, an immutable effective payload and a revision.
A child reuses the parent payload when possible. A parent-only change uses
the cached local contribution. The service compares affected groups with
type-sensitive equality, then compares bound paths for exact notification.
A single document patch changing both session and object scopes can refresh
both scopes synchronously. Observers see one net result. Updates to a masked
value are available through inspect() without an effective change signal.
The changed signal observes in-memory settings. It cannot certify save success.
The existing App commands still control when edits reach devices and displays.

Schema projection caches only the last requested schema's groups and active
document. A weak schema reference prevents stale identity reuse after unload.
The controller uses bound keys for local echo and line wrapping. The buffered
command editor applies its paste policy only in Buffered mode.
Device validation uses document(schema). Connection setup requests transport
only. A plugin that consumes a complete snapshot still incurs a temporary
whole-map merge, with literal keys preserved. The persistent source cache
stores only local values. Snapshot assembly, YAML mutation, validation and
widget creation have different costs from reading a bound key.

## Release verification

Windows x64, MSVC 2022, Qt 6.12.0, existing Release build. The synthetic
[SettingsTests fixture](../tools/tests/Settings/SettingsTests.cpp) reads
appearance/fontSize inherited from Workspace, with a different appearance
field overridden by the terminal. The baseline used the same dynamic read loop on dev 23cef85 before adding bound reads.
Each run starts a new process and checks the sum of 10,000 warm reads.

| Access | Five runs in ns/read | Median ns/read |
| --- | --- | ---: |
| Original overlay | 19665, 19523, 19482, 19959, 19791 | 19665 |
| Cached dynamic path | 733, 719, 713, 684, 685 | 713 |
| Bound integer key | 45, 38, 36, 35, 35 | 36 |

The dynamic read took about 1/28 of the original time. The bound path
excludes registration. No dialog opening or rendering time was measured.

| Live terminals | Distinct effective blocks including the parent |
| ---: | ---: |
| 1 | 5 |
| 10 | 14 |
| 100 | 104 |
| 1000 | 1004 |

The fixture asserts pointer identity counts after every insertion, then
changes the parent and checks shared inheritance across all terminals. Counts
exclude local inputs, slot objects, schema projections and allocator overhead.
No claim about process memory follows from the count.

The complete Release build and all 73 configured CTest suites passed.
The tests used synthetic settings and the default test environment. No physical
serial or external network acceptance was performed.

See the [native settings latency comparison](settings-performance.md) for dialog opening, navigation and search.
