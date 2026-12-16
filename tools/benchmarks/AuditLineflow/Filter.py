from termaster import Processor, Property, Input, Output, handles

class Filter(Processor):
    incoming = Input()
    outgoing = Output()
    @handles(incoming, output=outgoing)
    def process(self, data):
        return None if data.startswith(b"#") else data
