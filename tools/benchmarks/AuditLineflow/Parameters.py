from termaster import Processor, Property, Input, Output, handles

class Parameters(Processor):
    """## Usage

    Prepend a configurable UTF-8 prefix to each packet.

    ## Example and limits

    Default input `00 FF` produces `50 3A 00 FF`. Prefix length is limited to 256 Unicode characters.
    """
    incoming = Input()
    outgoing = Output()
    prefix = Property(str, default="P:", max_length=256, description="UTF-8 text prepended to each packet.")
    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.prefix.encode("utf-8") + data
