from termaster import Processor, Property, Input, Output, handles

class Replace(Processor):
    incoming = Input()
    outgoing = Output()
    @handles(incoming, output=outgoing)
    def process(self, data):
        return data.replace(b"ab", b"XY")
