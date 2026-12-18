"""One synthetic producer packet; no device access."""
from termaster import Processor, Input, Output, SendStatus, handles


class Producer(Processor):
    """## Usage

    Emit one synthetic packet from a managed worker at start.

    ## Example and limits

    Start emits `74 69 63 6B` (tick). Incoming packets produce no output. A full output queue fails the producer.
    """
    incoming = Input()
    outgoing = Output()

    def start(self):
        self.ctx.create_thread(self._produce)

    def _produce(self, stop):
        if stop.is_set():
            return
        result = self.outgoing(b"tick")
        if result.status == SendStatus.WouldBlock:
            raise RuntimeError("Producer queue full")

    @handles(incoming)
    def process(self, data):
        pass
