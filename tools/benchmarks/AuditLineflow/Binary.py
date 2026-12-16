from termaster import Processor, Property, Input, Output, handles

class Binary(Processor):
    incoming = Input()
    outgoing = Output()
    def start(self):
        self.pending = b""
    @handles(incoming, output=outgoing)
    def process(self, data):
        if len(self.pending) + len(data) > 65536:
            raise ValueError("buffer limit")
        self.pending += data
        result = []
        while self.pending and len(self.pending) >= self.pending[0] + 1:
            size = self.pending[0]
            result.append(self.pending[1:1 + size])
            self.pending = self.pending[1 + size:]
        return result
