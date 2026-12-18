from termaster import Processor, Property, Input, Output, handles

class Replace(Processor):
    """## Usage

    Replace every literal byte pair `ab` with `XY`.

    ## Example and limits

    Input `61 62 00` produces `58 59 00`. Matches do not span packets.
    """
    incoming = Input()
    outgoing = Output()
    @handles(incoming, output=outgoing)
    def process(self, data):
        return data.replace(b"ab", b"XY")
