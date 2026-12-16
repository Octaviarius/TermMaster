from termaster import Processor, Property, Input, Output, handles

class Upper(Processor):
    incoming = Input()
    outgoing = Output()
    @handles(incoming, output=outgoing)
    def process(self, data):
        return data.upper()
