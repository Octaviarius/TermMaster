from termaster import BoundedFrameBuffer, Input, Output, Processor, handles


class Delimiter(Processor):
    incoming = Input()
    outgoing = Output()

    def start(self):
        self.frames = BoundedFrameBuffer()

    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.frames.feed(data)

    def stop(self):
        self.frames.reset()
