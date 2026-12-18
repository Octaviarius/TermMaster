from termaster import BoundedFrameBuffer, Input, Output, Processor, handles


class Delimiter(Processor):
    """## Usage

    Accumulate bytes until a newline and emit each complete line including its delimiter.

    ## Example and limits

    Input `61` then `0A` produces `61 0A`. Incomplete trailing data is discarded on stop; the frame buffer is bounded.
    """
    incoming = Input()
    outgoing = Output()

    def start(self):
        self.frames = BoundedFrameBuffer()

    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.frames.feed(data)

    def stop(self):
        self.frames.reset()
