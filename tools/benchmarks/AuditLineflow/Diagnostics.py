from termaster import Processor, Property, Input, Output, handles

class Diagnostics(Processor):
    incoming = Input()
    outgoing = Output()
    @handles(incoming, output=outgoing)
    def process(self, data):
        if data.startswith(b"!"):
            self.ctx.log("invalid packet", level="error")
            raise ValueError("invalid packet")
        return data
