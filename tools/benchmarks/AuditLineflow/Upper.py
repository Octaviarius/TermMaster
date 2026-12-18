from termaster import Processor, Property, Input, Output, handles

class Upper(Processor):
    """## Usage

    Uppercase ASCII letters in each byte packet.

    ## Example and limits

    Input `61 5A 00` produces `41 5A 00`. Non-ASCII bytes remain unchanged.
    """
    incoming = Input()
    outgoing = Output()
    @handles(incoming, output=outgoing)
    def process(self, data):
        return data.upper()
