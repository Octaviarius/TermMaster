from termaster import Processor, Property, Input, Output, handles

class Parameters(Processor):
    incoming = Input()
    outgoing = Output()
    prefix = Property(str, default="P:", max_length=256)
    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.prefix.encode("utf-8") + data
