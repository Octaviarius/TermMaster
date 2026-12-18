"""Declared native child; requires Separate process execution in Termaster."""
from termaster import Processor, Input, Output, Node, handles


class Child(Processor):
    incoming = Input()
    outgoing = Output()
    encoder = Node("native.hex-encoder", separator="", letterCase="upper")

    @handles(incoming, output=outgoing)
    async def process(self, data):
        return await self.encoder.process(data)
