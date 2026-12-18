"""Paired synthetic request/ACK channel; input packets must already be framed."""
import asyncio
from termaster import Processor, Input, Output, handles


class Ack(Processor):
    """## Usage

    Send a framed request on Tx and wait for its matching ACK while Rx remains available.

    ## Example and limits

    Tx `hello` emits `REQ:hello`; Rx `ACK:hello` completes the request without terminal output. Ordinary Rx passes through. Packets must be framed; missing ACK fails after two seconds.
    """
    rx = Input(flow="rx")
    tx = Input(flow="tx")
    terminal = Output(flow="rx")
    device = Output(flow="tx")

    def start(self):
        self._ack = asyncio.Event()
        self._pending = None

    @handles(tx)
    async def transmit(self, data):
        self._ack.clear()
        self._pending = b"ACK:" + data
        try:
            await self.device(b"REQ:" + data)
            await asyncio.wait_for(self._ack.wait(), 2)
        finally:
            self._pending = None

    @handles(rx, output=terminal)
    def receive(self, data):
        if data.startswith(b"ACK:"):
            if data == self._pending:
                self._ack.set()
            return None
        return data
