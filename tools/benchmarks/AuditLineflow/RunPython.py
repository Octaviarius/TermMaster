"""Run ten SDK examples through the real isolated process host, not private _invoke."""
from pathlib import Path
from termaster import PacketRunner
import json
import time
import ctypes
from ctypes import wintypes

if not __debug__:
    raise SystemExit("Run without -O to keep fixture checks enabled")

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
def check_parameters():
    for name, defaults, expected in (("Parameters", {"prefix": "P:"}, b"P:x"),
                                     ("Checksum", {"check": False}, b"xx")):
        path = Path(__file__).with_name(name + ".py")
        for parameters in ({}, defaults):
            with PacketRunner(path, parameters=parameters) as client:
                assert client.packet(b"x") == [(0, expected)]
    path = Path(__file__).with_name("Parameters.py")
    prefix = "😀" * 256
    with PacketRunner(path, parameters={"prefix": prefix}) as client:
        assert client.packet(b"") == [(0, prefix.encode())]
    for name, config, reason in (("Parameters", {"prefix": prefix + "x"}, "maxLength"),
                                 ("Parameters", {"prefix": 1}, "must be str"),
                                 ("Checksum", {"check": 1}, "must be bool")):
        try:
            with PacketRunner(path.with_name(name + ".py"), parameters=config):
                raise AssertionError("invalid parameter accepted")
        except (ValueError, RuntimeError) as error:
            assert reason in str(error), error


def check_packet_regressions():
    root = Path(__file__).parent
    binary = b"\0\xff\x80aZ"
    for name in ("Pass", "Upper", "Replace", "Filter", "Diagnostics"):
        with PacketRunner(root / (name + ".py"), max_chunks=1) as client:
            assert client.packet(b"") == [(0, b"")], name
            expected = binary.upper() if name == "Upper" else binary
            assert client.packet(binary) == [(0, expected)], name
    with PacketRunner(root / 'Delimiter.py') as client:
        assert client.packet(b'a') == []
        assert client.packet(b'\n\nb\n') == [(0, b'a\n'), (0, b'\n'), (0, b'b\n')]
    with PacketRunner(root / 'Binary.py') as client:
        assert client.packet(b'\x02a') == []
        assert client.packet(b'\0\0\x01\xff') == [(0, b'a\0'), (0, b''), (0, b'\xff')]
    with PacketRunner(root / 'Duplex.py') as client:
        requests = {client.inject(binary, port): port for port in (0, 1)}
        packets = {}
        completed = []
        while len(completed) < 2:
            frame, payload = client.receive()
            request = frame['request']
            assert request in requests
            if frame['op'] == 'output':
                port = requests[request]
                assert frame['port'] == port
                packets[port] = payload
            else:
                assert frame['op'] == 'done' and not frame.get('error'), frame
                completed.append(request)
        assert packets == {0: binary.upper(), 1: binary.lower()}



check_parameters()
check_packet_regressions()
rows = []
for name in names:
    source = Path(__file__).with_name(name + ".py")
    start = time.perf_counter_ns()
    with PacketRunner(source, parameters={"prefix": "Q:"} if name == "Parameters" else {}) as client:
        startup = (time.perf_counter_ns() - start) / 1e6
        packet = client.packet
        data = b"\x03ab\0" if name == "Binary" else b"abZ\0\n"
        expected = {"Upper": data.upper(), "Replace": data.replace(b"ab", b"XY"), "Binary": b"ab\0", "Checksum": data + bytes([sum(data) & 255]), "Parameters": b"Q:" + data, "Duplex": data.upper()}.get(name, data)
        assert packet(data) == [(0, expected)], name
        if name == "Checksum":
            with PacketRunner(source, parameters={"check": True}) as checker:
                assert checker.packet(expected) == [(0, data)]
                try:
                    checker.packet(b"bad")
                except ValueError as exc:
                    assert "checksum mismatch" in str(exc)
                else:
                    raise AssertionError("invalid checksum accepted")
        if name == "Filter":
            assert packet(b"#drop") == []
        if name == "Duplex":
            assert packet(data, 1) == [(1, data.lower())]
        if name == "Diagnostics":
            try:
                packet(b"!")
            except ValueError as exc:
                assert "invalid packet" in str(exc) and client.logs
            else:
                raise AssertionError("expected handler failure")
        if name in ("Delimiter", "Binary"):
            assert packet(data[:1]) == []
            assert packet(data[1:]) == [(0, expected)]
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
print(json.dumps(rows, indent=2))
