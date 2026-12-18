from termaster import Processor, Property, Input, Output, handles

class Filter(Processor):
    """## Usage

    Drop packets beginning with the byte `#`.

    ## Example and limits

    Input `23 61` produces no output; input `00 61` is preserved. Empty packets pass through.
    """
    incoming = Input()
    outgoing = Output()
    @handles(incoming, output=outgoing)
    def process(self, data):
        return None if data.startswith(b"#") else data
