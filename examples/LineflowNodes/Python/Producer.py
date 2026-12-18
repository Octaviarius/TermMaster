"""One synthetic producer packet; no device access."""
from termaster import Processor, Input, Output, SendStatus, handles


class Producer(Processor):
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
