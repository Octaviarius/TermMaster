"""Single-node packet checks with explicit duplex injection and synthetic controls."""
import json
from pathlib import Path
import queue
import struct
import subprocess
import sys
import threading


class PacketRunner:
    """Run trusted source in a child process. Use as a context manager, one caller at a time."""

    def __init__(self, path, *, parameters=None, max_bytes=65536, max_chunks=1024, timeout=5, manual_clock=False, children=None):
        path = Path(path).resolve()
        source = path.read_text(encoding="utf-8")
        if not 0 < timeout <= 300:
            raise ValueError("timeout must be in (0, 300]")
        self._timeout = timeout
        self._request = 1
        self._hold = set()
        self._credits = {}
        self._children = children or {}
        self._max_pending = max_chunks
        self.events = []
        self._frames = queue.Queue(maxsize=64)
        self._closed = threading.Event()
        host = Path(__file__).resolve().parents[1] / "CodeflowHost.py"
        self.process = subprocess.Popen([sys.executable, "-I", "-B", "-u", str(host)],
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.DEVNULL)
        self._reader = threading.Thread(target=self._read, daemon=True)
        self._reader.start()
        self.logs = []
        try:
            self._send("create", testClock=manual_clock, source={"file": str(path), "code": source},
                       parameters=parameters or {},
                       directory=str(path.parent), limits={"maxBytes": max_bytes, "maxChunks": max_chunks})
            self._collect("ready")
        except BaseException:
            self.close()
            raise

    def _read(self):
        stream = self.process.stdout

        def exact(size):
            data = stream.read(size)
            if len(data) != size:
                raise EOFError("Codeflow host stopped")
            return data

        def publish(frame):
            while not self._closed.is_set():
                try:
                    self._frames.put(frame, timeout=0.1)
                    return
                except queue.Full:
                    continue

        try:
            while not self._closed.is_set():
                size = struct.unpack(">I", exact(4))[0]
                if not 0 < size <= 4 * 1024 * 1024:
                    raise ValueError("invalid header length")
                frame = json.loads(exact(size))
                if frame["protocol"] != 2 or not 0 <= frame["bytes"] <= 64 * 1024 * 1024:
                    raise ValueError("invalid Codeflow frame")
                publish((frame, exact(frame["bytes"])))
        except Exception as error:
            publish(error)

    def _send(self, op, data=b"", **fields):
        header = json.dumps(dict(op=op, protocol=2, bytes=len(data), node="example",
                                 request=fields.pop("request", self._request), **fields), allow_nan=False).encode()
        if len(header) > 4 * 1024 * 1024 or len(data) > 64 * 1024 * 1024:
            raise ValueError("packet or header exceeds host limit")
        self.process.stdin.write(struct.pack(">I", len(header)) + header + data)
        self.process.stdin.flush()

    def receive(self):
        """Consume one deterministic event, acknowledging output unless its port is held."""
        while True:
            try:
                value = self._frames.get(timeout=self._timeout)
            except queue.Empty:
                raise TimeoutError("Codeflow host did not respond") from None
            if isinstance(value, Exception):
                raise value
            frame, data = value
            op = frame["op"]
            if op == "call":
                callback = self._children.get(frame["alias"])
                if callback is None:
                    raise RuntimeError("no injected child callback: " + frame["alias"])
                try:
                    packets = callback(data, frame["port"], frame["configuration"])
                    for port, payload in packets:
                        self._send("call_output", payload, request=frame["request"], port=port)
                    self._send("call_done", request=frame["request"], error="")
                except Exception as error:
                    self._send("call_done", request=frame["request"], error=str(error))
                continue
            if op == "log":
                if len(self.logs) < 128:
                    self.logs.append(frame)
            if op == "output":
                if frame["port"] in self._hold:
                    if len(self._credits) >= self._max_pending:
                        raise ValueError("held output credit limit exceeded")
                    self._credits[frame["send"]] = frame["port"]
                else:
                    self._send("admitted", send=frame["send"])
            self.events.append((frame, data))
            if len(self.events) > self._max_pending:
                del self.events[0]
            return frame, data

    def hold(self, port=0):
        self._hold.add(port)

    def release(self, port=0):
        self._hold.discard(port)
        for send, target in list(self._credits.items()):
            if target == port:
                self._send("admitted", send=send)
                del self._credits[send]

    def inject(self, data, port=0):
        """Submit without waiting; receive() exposes cross-port completion order."""
        if self._closed.is_set():
            raise RuntimeError("runner closed")
        if not isinstance(data, bytes):
            raise TypeError("expected bytes")
        self._request += 1
        self._send("packet", data, port=port)
        return self._request

    def advance(self, seconds):
        """Advance the opt-in manual event-loop clock; consume the advanced event."""
        self._send("test_advance", seconds=seconds)

    def _collect(self, expected):
        outputs = []
        while True:
            frame, data = self.receive()
            if frame["op"] == "log":
                continue
            if frame.get("request") != self._request or frame["op"] not in ("output", expected):
                raise RuntimeError(frame.get("error") or "unexpected concurrent event; use receive()")
            if frame["op"] == "output":
                outputs.append((frame["port"], data))
            else:
                if frame.get("error"):
                    raise ValueError(frame["error"])
                return outputs

    def packet(self, data, port=0):
        self.logs.clear()
        self.inject(data, port)
        return self._collect("done")

    def close(self):
        if self._closed.is_set():
            return
        self._closed.set()
        try:
            if self.process.poll() is None:
                self._send("shutdown")
                self.process.wait(timeout=2)
        except (OSError, subprocess.TimeoutExpired):
            self.process.kill()
            self.process.wait()
        finally:
            self._reader.join()
            self.process.stdin.close()
            self.process.stdout.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()
