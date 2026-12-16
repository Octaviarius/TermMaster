from termaster import Processor, Property, Input, Output, handles

class Delimiter(Processor):
    incoming = Input()
    outgoing = Output()
    def start(self):
        self.pending = b""
    @handles(incoming, output=outgoing)
    def process(self, data):
        if len(self.pending) + len(data) > 65536:
            raise ValueError("buffer limit")
        self.pending += data
        parts = self.pending.split(b"\n")
        self.pending = parts.pop()
        return [part + b"\n" for part in parts]
