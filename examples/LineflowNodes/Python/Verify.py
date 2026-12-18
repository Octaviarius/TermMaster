"""Run packaged Python recipes using synthetic packets and an injected HEX child stand-in."""
from pathlib import Path
import unittest
from termaster import PacketRunner

ROOT = Path(__file__).parent


class RecipeTests(unittest.TestCase):
    def test_prefix(self):
        with PacketRunner(ROOT / "Prefix.py") as runner:
            self.assertEqual(runner.packet(b"\0\xff"), [(0, b"RX: \0\xff")])
            self.assertEqual(runner.packet(b""), [(0, b"RX: ")])
        with PacketRunner(ROOT / "Prefix.py", parameters={"prefix": "Q:"}) as runner:
            self.assertEqual(runner.packet(b"x"), [(0, b"Q:x")])

    def test_producer(self):
        with PacketRunner(ROOT / "Producer.py") as runner:
            frame, payload = runner.receive()
            self.assertEqual((frame["op"], frame["request"], frame["port"], payload),
                             ("output", 0, 0, b"tick"))
            self.assertEqual(runner.packet(b"ignored"), [])

    def test_ack_and_ordinary_rx_while_waiting(self):
        with PacketRunner(ROOT / "Ack.py") as runner:
            tx = runner.inject(b"hello", 1)
            frame, payload = runner.receive()
            self.assertEqual((frame["op"], frame["port"], payload), ("output", 1, b"REQ:hello"))
            ordinary = runner.inject(b"ordinary\0", 0)
            frame, payload = runner.receive()
            self.assertEqual((frame["request"], payload), (ordinary, b"ordinary\0"))
            frame, _ = runner.receive()
            self.assertEqual((frame["op"], frame["request"]), ("done", ordinary))
            ack = runner.inject(b"ACK:hello", 0)
            finished = {}
            while len(finished) < 2:
                frame, _ = runner.receive()
                self.assertEqual(frame["op"], "done")
                finished[frame["request"]] = frame.get("error", "")
            self.assertEqual(finished, {tx: "", ack: ""})

    def test_child_with_explicit_native_stand_in(self):
        calls = []
        def hex_stand_in(data, port, configuration):
            calls.append((port, configuration))
            return [(0, data.hex().upper().encode("ascii"))]
        with PacketRunner(ROOT / "Child.py", children={"encoder": hex_stand_in}) as runner:
            self.assertEqual(runner.packet(b"\0\xab\xff"), [(0, b"00ABFF")])
            self.assertEqual(runner.packet(b""), [(0, b"")])
        self.assertEqual(calls, [(0, {"separator": "", "letterCase": "upper"})] * 2)


if __name__ == "__main__":
    unittest.main()
