# Complete processing recipes

Use bounded framing or explicit binary conversion to process packets without implicit text decoding.

## Bounded LF framing across packets

This processor retains incomplete lines and emits LF-terminated byte packets.
NUL and invalid UTF-8 remain unchanged. No LF can mean zero output. Empty input
produces zero outputs. Limit includes the terminator. Overflow clears incomplete
buffer and raises; that failing invocation publishes no accumulated packets.
Shutdown discards an incomplete line without a final emission.

Test chunks 61 00 then 62 0A: expect exactly 61 00 62 0A after the second call.
Also test several lines in one packet and the limit. Output chunk/byte quotas
still apply. This deliberately avoids decoding partial UTF-8. Define framing and
decoder/error policy before treating a byte stream as text.

```python
from termaster import Processor, Property, Input, Output, handles

class Codeflow(Processor):
    limit = Property(int, default=4096, minimum=1, maximum=65536, description="Maximum buffered line bytes")
    incoming = Input()
    outgoing = Output()

    def start(self):
        self.pending = bytearray()

    @handles(incoming, output=outgoing)
    def process(self, data):
        result = []
        for byte in data:
            if len(self.pending) >= self.limit:
                self.pending.clear()
                raise ValueError("Line exceeds configured buffer limit")
            self.pending.append(byte)
            if byte == 10:
                result.append(bytes(self.pending))
                self.pending.clear()
        return result

    def stop(self):
        self.pending.clear()
```

## Binary-to-hex packet view

00 FF becomes ASCII 00 FF. This transforms data rather than changing terminal
display settings. Empty input produces one empty output packet. Encoding expands
output; keep byte quotas in mind.

```python
from termaster import Processor, Property, Input, Output, handles

class Codeflow(Processor):
    uppercase = Property(bool, default=True)
    incoming = Input()
    outgoing = Output()

    @handles(incoming, output=outgoing)
    def process(self, data):
        text = data.hex(" ")
        return (text.upper() if self.uppercase else text).encode("ascii")
```

## Related topics

- [Node encoder/pacer recipe](help:processing.codeflow.children) — Reuse catalog behavior
- [Paired processing](help:processing.codeflow.paired) — Keep lanes independent
