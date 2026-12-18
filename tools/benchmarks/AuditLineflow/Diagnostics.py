from termaster import Processor, Property, Input, Output, handles

class Diagnostics(Processor):
    """## Usage

    Reject packets beginning with `!` and report a synthetic error.

    ## Example and limits

    Input `21` logs an error and fails the invocation. Input `00 FF` is preserved; no raw payload is logged.
    """
    incoming = Input()
    outgoing = Output()
    @handles(incoming, output=outgoing)
    def process(self, data):
        if data.startswith(b"!"):
            self.ctx.log("invalid packet", level="error")
            raise ValueError("invalid packet")
        return data
