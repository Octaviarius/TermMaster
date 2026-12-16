"""Single-node, synchronous packet checks through the installed Codeflow host."""
import json
from pathlib import Path
import queue
import struct
import subprocess
import sys
import threading


class PacketRunner:
    """Run trusted source in a child process. Use as a context manager, one caller at a time."""

    def __init__(self, path, *, parameters=None, max_bytes=65536, max_chunks=1024, timeout=5):
        path = Path(path).resolve()
        source = path.read_text(encoding="utf-8")
        if not 0 < timeout <= 300:
            raise ValueError("timeout must be in (0, 300]")
        self._timeout = timeout
        self._request = 1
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
            self._send("create", source={"code": source}, parameters=parameters or {},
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
                if frame["protocol"] != 1 or not 0 <= frame["bytes"] <= 64 * 1024 * 1024:
                    raise ValueError("invalid Codeflow frame")
                publish((frame, exact(frame["bytes"])))
        except Exception as error:
            publish(error)

    def _send(self, op, data=b"", **fields):
        header = json.dumps(dict(op=op, bytes=len(data), node="example",
                                 request=self._request, **fields), allow_nan=False).encode()
        if len(header) > 4 * 1024 * 1024 or len(data) > 64 * 1024 * 1024:
            raise ValueError("packet or header exceeds host limit")
        self.process.stdin.write(struct.pack(">I", len(header)) + header + data)
        self.process.stdin.flush()

    def _collect(self, expected):
        outputs = []
        self.logs.clear()
        while True:
            try:
                value = self._frames.get(timeout=self._timeout)
            except queue.Empty:
                self.close()
                raise TimeoutError("Codeflow host did not respond") from None
            if isinstance(value, Exception):
                raise value
            frame, data = value
            op = frame["op"]
            if op == "log":
                if len(self.logs) < 128:
                    self.logs.append(frame)
            elif frame.get("request") != self._request or op not in ("output", expected):
                raise RuntimeError(frame.get("error") or "unsupported child call or asynchronous output")
            elif op == "output":
                outputs.append((frame["port"], data))
            else:
                if frame.get("error"):
                    raise ValueError(frame["error"])
                return outputs

    def packet(self, data, port=0):
        """Return ordered (output port, bytes) tuples. Handler failures raise ValueError."""
        if self._closed.is_set():
            raise RuntimeError("runner closed")
        if not isinstance(data, bytes):
            raise TypeError("expected bytes")
        self._request += 1
        self._send("packet", data, port=port)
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
