from termaster import Processor, Property, Input, Output, handles

class Pass(Processor):
    """## Usage

    Preserve each input packet unchanged.

    ## Example and limits

    Input `00 FF` produces `00 FF`. Empty packets are retained; no decoding occurs.
    """
    incoming = Input()
    outgoing = Output()
    @handles(incoming, output=outgoing)
    def process(self, data):
        return data
