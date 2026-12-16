from termaster import Processor, Property, Input, Output, handles

class Parameters(Processor):
    incoming = Input()
    outgoing = Output()
    prefix = Property(str, default="P:")
    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.prefix.encode("ascii") + data
