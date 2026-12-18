"""Prepend configurable UTF-8 text to every complete packet."""
from termaster import Processor, Property, Input, Output, handles, processor


@processor(title="Add prefix", group="Text", help="Prepend text to each packet")
class Prefix(Processor):
    incoming = Input()
    outgoing = Output()
    prefix = Property(str, default="RX: ", max_length=256, title="Prefix", group="Format")

    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.prefix.encode("utf-8") + data
