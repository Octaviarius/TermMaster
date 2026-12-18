"""Declared native child; requires Separate process execution in Termaster."""
from termaster import Processor, Input, Output, Node, handles


class Child(Processor):
    """## Usage

    Run each packet through the declared native HEX encoder child.

    ## Example and limits

    Input `00 AB FF` produces ASCII `00ABFF`. Requires Separate process execution and an available native.hex-encoder child.
    """
    incoming = Input()
    outgoing = Output()
    encoder = Node("native.hex-encoder", separator="", letterCase="upper")

    @handles(incoming, output=outgoing)
    async def process(self, data):
        return await self.encoder.process(data)
