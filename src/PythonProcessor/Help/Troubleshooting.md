# Errors and troubleshooting

Identify the failing stage, inspect its diagnostics and correct the concrete cause.

## Messages and corrective actions

| Message / symptom | Cause and corrective action |
| --- | --- |
| Cannot start Python | Choose an existing accessible matching interpreter |
| source must define one concrete Processor or specify className / select one concrete Processor subclass | Set Class explicitly or retain one discoverable concrete subclass |
| initialize state in start(), not __init__ | Remove custom constructor; initialize fields in start |
| Codeflow requires 1x1 or paired 2x2 ports | Declare supported shape; preserve inline variant topology |
| paired ports require one rx and one tx | Give each side exactly one rx and one tx |
| each declared input requires exactly one handler | Add one handles binding per Input; remove duplicates/stale inherited bindings |
| returned packets require a declared handler output | Set output=declared_output or emit explicitly and return None |
| handler cannot mix explicit output and returned packets | Choose one emission mechanism per invocation |
| packet must be bytes, bytearray or memoryview | Encode text; return concrete buffers, not generators/dictionaries |
| packet output quota exceeded | Reduce expansion/chunk count or configure suitable bounded limits |
| conditions require one unconditional finite selector | Use one unconditional string-choice/Enum selector |
| active configuration is immutable | Put counters/buffers in separate instance fields |
| unknown parameters | Remove stale keys or restore matching declarations |
| exact-range integer / finite exact-range number | Use correct finite types within ±(2^53−1) |
| does not match step | Align increments with minimum or zero |
| Python source changed; Check and Apply the new revision | Review external edits, Check and Apply deliberately |
| descriptor changed since approval | Inspect/check/re-publish intended source/import-derived metadata |
| Declared Node children require a published workspace Codeflow | Inline occurrences cannot declare catalog children |
| Embedded does not support declared Node children | Select Process or remove dependencies |
| Embedded unavailable/incompatible interpreter | Use supported base CPython/helper or select Process |
| execution deadline exceeded | Inspect blocking work/startup and configured Process budget |
| processor is stopping / packet invocation has completed | Stop late publication; use owned tasks and valid lifetimes |
| ModuleNotFoundError | Correct interpreter installation/relative imports; ambient PYTHONPATH is not configuration |

## Diagnose and recover

First Check and inspect Properties/Ports, then Test one small HEX packet and read
Diagnostics. Click traceback source locations. Separate import, startup and packet
failures. Check does not establish that every runtime path works.

For missing text inspect HEX and packet counts: None means no packet; an empty
byte buffer means one empty packet. Preserve framing/decoder state across chunks.
For paired ordering inspect actual ports and await ordering.

On Save conflict, preserve both intended edits before reconciling/reloading. If
source saved but publication failed, fix the workspace error and Apply again.
Stop/Restart controls processing; it does not prove device delivery or transport
closure. Embedded blocking Python/native work has no enforced timeout. Use Process
when forced deadlines are required and still make cleanup cooperative.

Examples use synthetic data; they do not send real-device commands or access an
external network.

## Related topics

- [Execution](help:processing.codeflow.execution)
- [Packet rules](help:processing.codeflow.packets)
- [Widget catalog](help:developer.widgets)
