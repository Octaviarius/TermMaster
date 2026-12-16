"""Run ten SDK examples through the real isolated process host, not private _invoke."""
from pathlib import Path
import importlib.util
import json
import time
import ctypes
from ctypes import wintypes

if not __debug__:
    raise SystemExit("Run without -O to keep fixture checks enabled")

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location("SdkTests", ROOT / "tools/tests/Python/SdkTests.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
class Memory(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("faults", wintypes.DWORD)] + [(n, ctypes.c_size_t) for n in ("peak", "working", "a", "b", "c", "d", "e", "f")]
def memory(pid):
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    psapi = ctypes.WinDLL("psapi")
    psapi.GetProcessMemoryInfo.argtypes = [wintypes.HANDLE, ctypes.POINTER(Memory), wintypes.DWORD]
    handle = kernel.OpenProcess(0x410, False, pid)
    info = Memory()
    info.cb = ctypes.sizeof(info)
    ok = psapi.GetProcessMemoryInfo(handle, ctypes.byref(info), info.cb)
    kernel.CloseHandle(handle)
    if not ok: raise ctypes.WinError()
    return info.working, info.peak
names = "Pass Upper Replace Filter Delimiter Binary Checksum Parameters Duplex Diagnostics".split()
rows = []
for name in names:
    client = module.Client()
    try:
        code = Path(__file__).with_name(name + ".py").read_text(encoding="utf-8")
        start = time.perf_counter_ns()
        client.send("create", request=1, node="a", source={"code": code}, parameters={"prefix": "Q:"} if name == "Parameters" else {}, limits={"maxBytes": 65536, "maxChunks": 1024})
        ready, _ = client.receive()
        assert ready["op"] == "ready", ready
        startup = (time.perf_counter_ns() - start) / 1e6
        def packet(data, port=0):
            client.send("packet", data, node="a", request=2, port=port)
            outputs = []
            logs = []
            while True:
                frame, value = client.receive()
                if frame["op"] == "output": outputs.append((frame["port"], value))
                elif frame["op"] == "log": logs.append(frame)
                elif frame["op"] == "done": return outputs, frame.get("error", ""), logs
                else: raise AssertionError(frame)
        data = b"\x03ab\0" if name == "Binary" else b"abZ\0\n"
        expected = {"Upper": data.upper(), "Replace": data.replace(b"ab", b"XY"), "Binary": b"ab\0", "Checksum": data + bytes([sum(data) & 255]), "Parameters": b"Q:" + data, "Duplex": data.upper()}.get(name, data)
        outputs, error, _ = packet(data)
        assert outputs == [(0, expected)] and not error, (name, outputs, error)
        if name == "Checksum":
            client.send("create", request=3, node="check", source={"code": code}, parameters={"check": True})
            assert client.receive()[0]["op"] == "ready"
            for payload, valid in ((expected, True), (b"bad", False)):
                client.send("packet", payload, node="check", request=4, port=0)
                frames = []
                while True:
                    frame, value = client.receive()
                    frames.append((frame, value))
                    if frame["op"] == "done": break
                assert bool(frame.get("error")) != valid
                if valid: assert frames[0][1] == data
        if name == "Filter": assert packet(b"#drop")[0] == []
        if name == "Duplex": assert packet(data, 1)[0] == [(1, data.lower())]
        if name == "Diagnostics":
            outputs, error, logs = packet(b"!")
            assert not outputs and error and logs
        if name in ("Delimiter", "Binary"):
            assert packet(data[:1])[0] == []
            assert packet(data[1:])[0] == [(0, expected)]
        samples = []
        start = time.perf_counter_ns()
        for _ in range(1000):
            tick = time.perf_counter_ns()
            packet(data)
            samples.append((time.perf_counter_ns() - tick) / 1000)
        elapsed = (time.perf_counter_ns() - start) / 1e9
        samples.sort()
        working, peak = memory(client.process.pid)
        rows.append(dict(case=name, iterations=1000, p50_us=samples[500], p95_us=samples[950], p99_us=samples[990], packets_s=1000/elapsed, create_ms=startup, working_set_bytes=working, peak_working_set_bytes=peak))
    finally:
        client.close()
output = ROOT / "docs/audit/benchmarks/LineflowPython.json"
output.write_text(json.dumps(rows, indent=2), encoding="utf-8")
print(json.dumps(rows, indent=2))
