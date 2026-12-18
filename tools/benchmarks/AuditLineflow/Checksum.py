from termaster import Processor, Property, Input, Output, handles

class Checksum(Processor):
    """## Usage

    Append an eight-bit sum, or validate and strip it in check mode.

    ## Example and limits

    Default input `01 02` produces `01 02 03`. Check mode rejects empty input and mismatched sums.
    """
    incoming = Input()
    outgoing = Output()
    check = Property(bool, default=False, description="Validate and strip the final checksum instead of appending one.")
    def verify(self, data):
        if not data or sum(data[:-1]) & 255 != data[-1]:
            raise ValueError("checksum mismatch")
        return data[:-1]
    @handles(incoming, output=outgoing)
    def process(self, data):
        if self.check:
            return self.verify(data)
        return data + bytes([sum(data) & 255])
