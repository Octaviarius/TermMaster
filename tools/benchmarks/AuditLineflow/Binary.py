from termaster import BoundedFrameBuffer, Input, Output, Processor, handles


class Binary(Processor):
    incoming = Input()
    outgoing = Output()

    def start(self):
        self.frames = BoundedFrameBuffer(delimiter=None)

    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.frames.feed(data)

    def stop(self):
        self.frames.reset()
