from termaster import BoundedFrameBuffer, Input, Output, Processor, handles


class Binary(Processor):
    """## Usage

    Decode frames prefixed by one unsigned length byte.

    ## Example and limits

    Input `02 61 00` produces payload `61 00`. Split frames are buffered and incomplete trailing frames are discarded on stop.
    """
    incoming = Input()
    outgoing = Output()

    def start(self):
        self.frames = BoundedFrameBuffer(delimiter=None)

    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.frames.feed(data)

    def stop(self):
        self.frames.reset()
