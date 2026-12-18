"""Small bounded framing helper for packet handlers."""


class BoundedFrameBuffer:
    """Retain incomplete frames. Overflow resets state and rejects the whole call."""

    def __init__(self, *, max_bytes=65536, max_frames=1024, delimiter=b"\n"):
        if type(max_bytes) is not int or max_bytes < 1:
            raise ValueError("max_bytes must be positive")
        if type(max_frames) is not int or max_frames < 1:
            raise ValueError("max_frames must be positive")
        if delimiter is not None and (type(delimiter) is not bytes or not 1 <= len(delimiter) <= max_bytes):
            raise ValueError("expected a nonempty bounded delimiter or None for a length prefix")
        self._limit = max_bytes
        self._frames = max_frames
        self._delimiter = delimiter
        self.reset()

    def reset(self):
        self._pending = b""

    def feed(self, data):
        """Keep delimiters, or remove a one-byte unsigned length prefix."""
        if not isinstance(data, bytes):
            raise TypeError("expected bytes")
        if len(data) > self._limit - len(self._pending):
            self.reset()
            raise ValueError("frame byte limit exceeded, buffer reset")
        block = self._pending + data
        start = 0
        result = []
        while start < len(block):
            if self._delimiter is None:
                end = start + 1 + block[start]
                if end > len(block):
                    break
            else:
                position = block.find(self._delimiter, start)
                if position < 0:
                    break
                end = position + len(self._delimiter)
            if len(result) >= self._frames:
                self.reset()
                raise ValueError("frame count limit exceeded, buffer reset")
            result.append(block[start + int(self._delimiter is None):end])
            start = end
        self._pending = block[start:]
        return result
