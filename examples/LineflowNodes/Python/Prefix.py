"""Prepend configurable UTF-8 text to every complete packet."""
from termaster import Processor, Property, Input, Output, handles, processor


@processor(title="Add prefix", group="Text", description="Prepend text to each packet")
class Prefix(Processor):
    """## Usage

    Prepend configurable UTF-8 text to every packet.

    ## Example and limits

    Default input `00 FF` produces `52 58 3A 20 00 FF`. The prefix is limited to 256 characters; payload bytes are preserved.
    """
    incoming = Input()
    outgoing = Output()
    prefix = Property(str, default="RX: ", max_length=256, title="Prefix", group="Format", description="UTF-8 text prepended to each packet.")

    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.prefix.encode("utf-8") + data
