from termaster import Processor, Property, Input, Output, handles

class Duplex(Processor):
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
