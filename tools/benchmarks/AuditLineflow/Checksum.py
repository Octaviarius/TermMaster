from termaster import Processor, Property, Input, Output, handles

class Checksum(Processor):
    incoming = Input()
    outgoing = Output()
    check = Property(bool, default=False)
    def verify(self, data):
        if not data or sum(data[:-1]) & 255 != data[-1]:
            raise ValueError("checksum mismatch")
        return data[:-1]
    @handles(incoming, output=outgoing)
    def process(self, data):
        if self.check:
            return self.verify(data)
        return data + bytes([sum(data) & 255])
