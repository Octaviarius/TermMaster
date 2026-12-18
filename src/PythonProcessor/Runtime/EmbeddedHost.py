"""Cooperative embedded execution using the production SDK, without stdio changes."""
import asyncio
import hashlib
import inspect
from pathlib import Path
import sys
import traceback
import types

from termaster import Processor
from termaster.Sdk import Context, Output, describe, descriptors


def load(source):
    filename = source.get("file") or "<EmbeddedCodeflow>"
    code = source.get("code")
    if code is None:
        code = Path(filename).read_text(encoding="utf-8")
    if not isinstance(code, str) or not code or len(code.encode("utf-8")) > 2 * 1024 * 1024:
        raise ValueError("embedded source must contain 1 byte to 2 MiB")
    package_name = "_termaster_embedded_" + hashlib.sha256((filename + "\0" + code).encode()).hexdigest()
    module_name = package_name + ".main"
    module = sys.modules.get(module_name)
    if module is None:
        package = types.ModuleType(package_name)
        package.__path__ = [str(Path(filename).absolute().parent)]
        package.__package__ = package_name
        sys.modules[package_name] = package
        module = types.ModuleType(module_name)
        module.__file__ = filename
        module.__package__ = package_name
        sys.modules[module_name] = module
        try:
            exec(compile(code, filename, "exec"), module.__dict__)
        except BaseException:
            for key in list(sys.modules):
                if key == package_name or key.startswith(package_name + "."):
                    del sys.modules[key]
            raise
    name = source.get("className")
    if name:
        candidates = [getattr(module, name)]
    else:
        candidates = list(dict.fromkeys(value for value in vars(module).values()
                          if inspect.isclass(value) and value is not Processor and issubclass(value, Processor)
                          and value.__module__ == module_name and not inspect.isabstract(value)))
        candidates = [value for value in candidates if not any(other is not value and issubclass(other, value) for other in candidates)]
    if len(candidates) != 1 or not inspect.isclass(candidates[0]) or not issubclass(candidates[0], Processor):
        raise ValueError("select one concrete Processor subclass")
    candidates[0]._documentation_root = str(Path(source["file"]).resolve().parent) if source.get("file") else None
    return candidates[0]


async def maybe(value):
    if inspect.isawaitable(value):
        return await value
    return value


class Engine:
    def __init__(self, source, parameters, limits, directory):
        cls = load(source)
        expected = source.get("description")
        self.description = describe(cls, checked_documentation=(expected or {}).get("documentation"))
        if expected is not None and any(self.description.get(k) != v for k, v in expected.items()):
            raise ValueError("embedded descriptor changed since approval")
        if self.description["nodes"]:
            raise ValueError("Embedded execution does not support declared Node children; select Process execution")
        if cls.__init__ is not Processor.__init__:
            raise TypeError("initialize Processor state in start(), not __init__")
        self.events = []
        self.tasks = {}
        self.ready = False
        self.stopping = False
        self.stopped = False
        self.failure = ""
        self.diagnostics = ""
        self._max_bytes = limits["maxBytes"]
        self._max_chunks = limits["maxChunks"]
        self._pending_bytes = 0
        self._pending_chunks = 0
        self._loop_closed = False
        self._send_sequence = 0
        self._sends = {}
        outputs = list(descriptors(cls, Output).values())
        self.context = Context(lambda output, data, request: self._output(outputs.index(output), data, request),
                               self._unsupported, self._log, limits)
        self.context._publish_result = lambda output, data, request: self._output(
            outputs.index(output), data, request, final=True)
        self.instance = cls.__new__(cls)
        Processor.__init__(self.instance, parameters=parameters, directory=directory, context=self.context)
        self.loop = asyncio.new_event_loop()
        self.start_task = self.loop.create_task(self._start())

    def _log(self, level, message):
        if len(self.diagnostics) < 65536:
            self.diagnostics = (self.diagnostics + str(level) + ": " + str(message) + "\n")[:65536]

    async def _unsupported(self, *args):
        raise RuntimeError("Embedded execution does not support declared Node children; select Process execution")

    def _output(self, port, data, request, final=False):
        if self._pending_bytes + len(data) > self._max_bytes or self._pending_chunks >= self._max_chunks:
            raise ValueError("embedded pending output quota exceeded")
        self._pending_bytes += len(data)
        self._pending_chunks += 1
        self._send_sequence += 1
        send = self._send_sequence
        future = self.loop.create_future()
        self._sends[send] = (future, len(data))
        self.events.append(("output", request, port, bytes(data), send, final))
        return future

    def ack(self, send, error=""):
        entry = self._sends.pop(send, None)
        if entry is None:
            return
        future, size = entry
        self._pending_bytes -= size
        self._pending_chunks -= 1
        if not future.done():
            if error:
                future.set_exception(RuntimeError(error))
            else:
                future.set_result(None)

    async def _start(self):
        self.context._bind_loop()
        try:
            await maybe(self.instance.start())
            if not self.stopping:
                self.context._activate_threads()
                self.ready = True
        except asyncio.CancelledError:
            pass
        except BaseException:
            self.failure = traceback.format_exc()[-32768:]

    def accept(self, port, data, request):
        if not self.ready or self.stopping or self.failure:
            return False
        if type(port) is not int or not 0 <= port < len(self.description["inputs"]):
            raise ValueError("invalid embedded input port")
        if len(data) > self._max_bytes:
            raise ValueError("embedded input exceeds byte limit")
        if port in self.tasks:
            return False
        self.tasks[port] = self.loop.create_task(self._packet(port, data, request))
        return True

    async def _packet(self, port, data, request):
        error = ""
        try:
            if await self.instance._invoke(port, data, request):
                return
        except asyncio.CancelledError:
            return
        except BaseException:
            error = traceback.format_exc()[-32768:]
        finally:
            self.tasks.pop(port, None)
        self.events.append(("done", request, error))

    async def _stop(self):
        try:
            pending = [self.start_task, *self.tasks.values()]
            for task in pending:
                task.cancel()
            await asyncio.gather(*pending, return_exceptions=True)
            await self.context.close()
            await maybe(self.instance.stop())
        except BaseException:
            self.failure = traceback.format_exc()[-32768:]
        finally:
            # Cancellation of an asyncio Future does not stop its native worker.
            # Join the loop's executor before acknowledging processor quiescence.
            pending = [task for task in asyncio.all_tasks(self.loop)
                       if task is not asyncio.current_task() and not task.done()]
            for task in pending:
                task.cancel()
            await asyncio.gather(*pending, return_exceptions=True)
            await self.loop.shutdown_asyncgens()
            await self.loop.shutdown_default_executor()
            self.stopped = True

    def cancel(self):
        if not self.stopping:
            self.stopping = True
            self.events.clear()
            for future, _ in self._sends.values():
                future.cancel()
            self._sends.clear()
            self._pending_bytes = 0
            self._pending_chunks = 0
            self.loop.create_task(self._stop())

    def pump(self):
        if self._loop_closed:
            return [], self.ready, True, False, self.failure
        self.loop.call_soon(self.loop.stop)
        self.loop.run_forever()
        events, self.events = self.events, []
        busy = not self.ready or bool(self.tasks) or bool(self.context._tasks) or self.context._wake_pending or self.stopping
        # Credit wakes and native acknowledgements drive a fully parked engine.
        # Timed or already scheduled Python work still needs cooperative ticks.
        if self._sends and not self.loop._ready and not self.loop._scheduled and not self.stopping:
            busy = False
        if self.stopped:
            busy = False
            self.loop.close()
            self._loop_closed = True
        return events, self.ready, self.stopped, busy, self.failure
