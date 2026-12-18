from termaster import Processor, Property, Input, Output, handles

class Duplex(Processor):
    """## Usage

    Uppercase ASCII bytes on Rx and lowercase ASCII bytes on Tx.

    ## Example and limits

    Rx input `61 5A` produces `41 5A`; Tx produces `61 7A`. Non-ASCII bytes are preserved.
    """
    incoming = Input(flow="rx")
    outgoing = Output(flow="rx")
    tx_in = Input(flow="tx")
    tx_out = Output(flow="tx")
    @handles(tx_in, output=tx_out)
    def transmit(self, data):
        return data.lower()
    @handles(incoming, output=outgoing)
    def process(self, data):
        return data.upper()
