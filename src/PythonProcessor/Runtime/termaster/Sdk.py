"""Descriptors and bounded execution shared by inspection and the process host."""
import asyncio
import contextvars
import inspect
import math
import re
import base64
import threading
import weakref
from collections import deque
from dataclasses import dataclass
from enum import Enum
from pathlib import Path
from types import MappingProxyType

_current = contextvars.ContextVar("termaster_packet", default=None)
_EXACT = 2 ** 53 - 1


def plain(value):
    if isinstance(value, Enum):
        return plain(value.value)
    if isinstance(value, Path):
        return str(value)
    return value


@dataclass(frozen=True)
class Condition:
    selector: object
    value: object


class Property:
    def __init__(self, type, *, default=None, minimum=None, maximum=None, step=None,
                 choices=None, title=None, group=None, description=None, documentation=None, widget=None,
                 when=None, order=None, read_only=False, max_length=None, **options):
        if type not in (bool, int, float, str, Path) and not (inspect.isclass(type) and issubclass(type, Enum)):
            raise TypeError("Property supports bool, int, float, str, Path and Enum")
        self.type = type
        self.default = default
        self.minimum = minimum
        self.maximum = maximum
        self.step = step
        self.choices = choices
        self.title = title
        self.group = group
        self.description = description
        self.documentation = documentation
        self.widget = widget
        self.when = when
        self.order = order
        if max_length is not None and (type is not str or max_length.__class__ is not int
                                       or not 0 <= max_length <= _EXACT):
            raise ValueError("max_length requires a string and a nonnegative exact integer")
        self.max_length = max_length
        self.read_only = read_only
        if "help" in options:
            raise TypeError("Property(help=...) was replaced by description=...")
        self.options = options
        self.name = None

    def __set_name__(self, owner, name):
        self.name = name

    def __get__(self, instance, owner=None):
        return self if instance is None else instance._configuration[self.name]

    def __set__(self, instance, value):
        raise AttributeError("active configuration is immutable")

    def is_(self, value):
        return Condition(self, value)

    def values(self):
        if inspect.isclass(self.type) and issubclass(self.type, Enum):
            return [plain(v) for v in self.type]
        return list(self.choices) if self.choices is not None else None

    def validate(self, value, directory):
        kind = self.type
        raw = plain(value)
        if kind is bool and type(raw) is not bool:
            raise TypeError(f"{self.name} must be bool")
        if kind is int and (type(raw) is not int or abs(raw) > _EXACT):
            raise ValueError(f"{self.name} must be an exact-range integer")
        if kind is float:
            if type(raw) not in (float, int) or not math.isfinite(raw) or abs(raw) > _EXACT:
                raise ValueError(f"{self.name} must be a finite exact-range number")
            value = float(raw)
        if kind is str and not isinstance(raw, str):
            raise TypeError(f"{self.name} must be str")
        if self.max_length is not None and len(raw) > self.max_length:
            raise ValueError(f"{self.name} exceeds maxLength {self.max_length}")
        if kind is Path:
            if not isinstance(raw, str):
                raise TypeError(f"{self.name} must be a path string")
            value = Path(raw)
            if not value.is_absolute():
                value = Path(directory) / value
        if inspect.isclass(kind) and issubclass(kind, Enum):
            value = kind(raw)
        choices = self.values()
        if choices is not None and raw not in choices:
            raise ValueError(f"{self.name} is outside its choices")
        if self.minimum is not None and raw < self.minimum:
            raise ValueError(f"{self.name} is below minimum")
        if self.maximum is not None and raw > self.maximum:
            raise ValueError(f"{self.name} is above maximum")
        if self.step is not None and isinstance(raw, (int, float)):
            delta = (raw - (self.minimum or 0)) / self.step
            if not math.isclose(delta, round(delta), abs_tol=1e-9):
                raise ValueError(f"{self.name} does not match step")
        return value

    def schema(self, order):
        kind = self.type
        values = self.values()
        if inspect.isclass(kind) and issubclass(kind, Enum):
            if not values or len({type(v) for v in values}) != 1 or type(values[0]) not in (str, int, float, bool):
                raise ValueError("Enum values must have one supported scalar type")
            kind = type(values[0])
            if kind in (int, float) and any(not math.isfinite(v) or abs(v) > _EXACT for v in values):
                raise ValueError("Enum values exceed exact numeric range")
        result = {"type": {bool: "boolean", int: "integer", float: "number", str: "string", Path: "string"}[kind],
                  "title": self.title or self.name.replace("_", " ").capitalize(),
                  "default": plain(self.default), "x-settings-path": self.name,
                  "x-order": self.order if self.order is not None else order}
        for key, value in (("minimum", self.minimum), ("maximum", self.maximum),
                           ("multipleOf", self.step), ("maxLength", self.max_length), ("description", self.description),
                           ("x-group", self.group), ("x-widget", self.widget)):
            if value is not None:
                result[key] = value
        if self.read_only:
            result["readOnly"] = True
        if values is not None:
            result["enum"] = values
        options = dict(self.options)
        if isinstance(self.choices, dict):
            options["labels"] = list(self.choices.values())
        if self.type is Path:
            result["x-widget"] = self.widget or ("directoryPath" if options.pop("kind", None) == "directory" else "filePath")
        if options:
            result["x-widget-options"] = options
        for value in (self.minimum, self.maximum, self.step):
            if value is not None and (type(value) not in (int, float) or not math.isfinite(value) or abs(value) > _EXACT):
                raise ValueError("numeric constraints exceed exact numeric range")
        if self.step is not None and self.step <= 0:
            raise ValueError("step must be positive")
        self.validate(self.default, ".")
        return result


class _Port:
    def __init__(self, type=bytes, *, title=None, flow=None, description=None):
        if type is not bytes:
            raise TypeError("ports carry bytes only")
        if flow not in (None, "rx", "tx"):
            raise ValueError("flow must be rx or tx")
        self.title = title
        self.flow = flow
        self.description = description
        self.name = None

    def __set_name__(self, owner, name):
        self.name = name

    def __get__(self, instance, owner=None):
        return self if instance is None else BoundPort(instance, self)

    def __set__(self, instance, value):
        raise AttributeError("port binding is immutable")


class Input(_Port):
    pass


class Output(_Port):
    pass


class SendStatus(Enum):
    Accepted = "accepted"
    WouldBlock = "would-block"
    Closed = "closed"


class SendResult:
    def __init__(self, status, context=None, pending=None):
        self.status = status
        self._context = context
        self._pending = pending
        self._origin = pending[3] if pending else None
        self._awaited = False

    def __await__(self):
        async def wait():
            if self._awaited:
                raise RuntimeError("send result can only be awaited once")
            self._awaited = True
            if self._context is not None and (self._context.cancelled or asyncio.get_running_loop() is not self._context._loop):
                raise RuntimeError("send outside its live context")
            if self._origin is not None and (_current.get() is not self._origin or self._origin["closed"]):
                raise RuntimeError("packet invocation completed")
            if self.status == SendStatus.Closed:
                raise RuntimeError("output route closed")
            if self.status == SendStatus.Accepted:
                return SendStatus.Accepted
            context = self._context
            if threading.get_ident() != context._owner_thread:
                raise RuntimeError("send waits require the owner loop")
            with context._send_lock:
                context._waiters.append(self)
            try:
                while True:
                    context._capacity.clear()
                    if context._stopping:
                        raise RuntimeError("output route closed")
                    if context._retry(self):
                        return SendStatus.Accepted
                    await context._capacity.wait()
            finally:
                with context._send_lock:
                    context._waiters.remove(self)
                    self._pending = None
                context._capacity.set()
        return wait().__await__()


class BoundPort:
    def __init__(self, instance, descriptor):
        self._instance = instance
        self._descriptor = descriptor

    def __call__(self, data):
        if not isinstance(self._descriptor, Output):
            raise TypeError("only output ports send")
        return self._instance.ctx._send(self._descriptor, data)



def handles(input, *, output=None):
    if not isinstance(input, Input) or (output is not None and not isinstance(output, Output)):
        raise TypeError("handles requires declared input/output descriptors")
    def decorate(function):
        function._termaster_handler = (input, output)
        return function
    return decorate


def processor(*, title=None, group=None, description=None, documentation=None,
              documentation_file=None, help_topic=None, related=None, author=None, version=None, icon=None):
    def decorate(cls):
        cls._metadata = dict(title=title, group=group, description=description, documentation=documentation,
                             documentation_file=documentation_file, help_topic=help_topic, related=related,
                             author=author, version=version, icon=icon)
        return cls
    return decorate


class Node:
    def __init__(self, id, **configuration):
        if not isinstance(id, str) or not id:
            raise ValueError("child processor ID must be nonempty")
        self.id = id
        self.configuration = dict(configuration)

    def __set_name__(self, owner, name):
        self.name = name

    def __get__(self, instance, owner=None):
        return self if instance is None else BoundNode(instance, self)

    def __set__(self, instance, value):
        raise AttributeError("child binding is immutable")


class BoundNode:
    def __init__(self, instance, node):
        self._instance = instance
        self._node = node

    async def process(self, data, *, port=0, with_ports=False):
        results = await self._instance.ctx._call(self._node, packet(data), port)
        return results if with_ports else [result.data for result in results]


@dataclass(frozen=True)
class ChildPacket:
    """Owned child output; returned by Node.process(..., with_ports=True)."""
    data: bytes
    port: int


def descriptors(cls, kind):
    members = {}
    for base in reversed(cls.__mro__):
        for name, value in vars(base).items():
            if name in members:
                del members[name]
            if isinstance(value, kind):
                members[name] = value
    if kind in (Input, Output) and len(members) == 2:
        members = dict(sorted(members.items(), key=lambda item: 0 if item[1].flow == "rx" else 1))
    return members


def validate_directives(name, body):
    kinds = {"diagram", "parameters", "inputs", "outputs", "configuration", "related"}
    seen = set()
    lines = ["", *body.splitlines(), ""]
    fence = ""
    for index in range(1, len(lines) - 1):
        line = lines[index]
        if fence:
            token = line.strip()
            if token.startswith(fence) and not token.strip(fence[0]):
                fence = ""
            continue
        opening = re.match(r"^ {0,3}([~]{3,}|[\x60]{3,})", line)
        if opening:
            fence = opening.group(1)
            continue
        marker = re.fullmatch(r"\{\{node\.([a-zA-Z0-9_-]+)\}\}\s*", line)
        if marker and not lines[index - 1].strip() and not lines[index + 1].strip():
            kind = marker.group(1)
            if kind not in kinds or kind in seen:
                raise ValueError(f"{name}: unknown or repeated node directive: {kind}")
            seen.add(kind)


def documentation_record(cls, props):
    metadata = cls.__dict__.get("_metadata", {})
    body = metadata.get("documentation")
    filename = metadata.get("documentation_file")
    if body is not None and filename is not None:
        raise ValueError(f"{cls.__name__}: documentation and documentation_file conflict")
    root = getattr(cls, "_documentation_root", None)
    article = Path(root) if root else None
    if filename is not None:
        if Path(filename).is_absolute() or ".." in Path(filename).parts or ":" in filename or filename.startswith(("/", "\\")):
            raise ValueError(f"{cls.__name__}: unsafe documentation file")
        if article is None:
            raise ValueError(f"{cls.__name__}: inline documentation requires embedded text")
        path = (article / filename).resolve()
        if not path.is_relative_to(article.resolve()) or path.stat().st_size > 262144:
            raise ValueError(f"{cls.__name__}: unsafe or oversized documentation file")
        body = path.read_text(encoding="utf-8")
        article = path.parent
    if body is None:
        body = cls.__dict__.get("__doc__") or ""
    if filename is None:
        body = inspect.cleandoc(body)
    fields = {name: p.documentation for name, p in props.items() if p.documentation is not None}
    if len((body + "".join(fields.values())).encode("utf-8")) > 262144:
        raise ValueError(f"{cls.__name__}: documentation exceeds 256 KiB")
    validate_directives(cls.__name__, body)
    links = metadata.get("related") or []
    if not isinstance(links, (tuple, list)) or len(links) > 256 or not all(isinstance(x, str) for x in links):
        raise ValueError(f"{cls.__name__}: expected a list of related node IDs")
    related = list(dict.fromkeys(links))
    guide = metadata.get("help_topic") or ""
    if any(not isinstance(x, str) or len(x) > 256 or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]*", x) for x in related + ([guide] if guide else [])):
        raise ValueError(f"{cls.__name__}: invalid documentation identifier")
    assets = {}
    asset_bytes = 0
    for reference in re.findall(r"!\[[^\]]*\]\(([^)]+)\)", body + "\n" + "\n".join(fields.values())):
        if reference in assets:
            continue
        if len(assets) >= 64 or not re.fullmatch(r"[a-zA-Z0-9_./ -]+", reference):
            raise ValueError(f"{cls.__name__}: invalid image name or too many images")
        if article is None or not root:
            raise ValueError(f"{cls.__name__}: inline images require a module root")
        if Path(reference).is_absolute() or ".." in Path(reference).parts or ":" in reference or reference.startswith(("/", "\\")):
            raise ValueError(f"{cls.__name__}: unsafe documentation image")
        path = (article / reference).resolve()
        if not path.is_relative_to(Path(root).resolve()) or path.suffix.lower() not in (".png", ".jpg", ".jpeg"):
            raise ValueError(f"{cls.__name__}: unsafe documentation image {reference}")
        if path.stat().st_size > 4 * 1024 * 1024:
            raise ValueError("documentation image exceeds limit")
        asset_bytes += path.stat().st_size
        if asset_bytes > 16 * 1024 * 1024 or asset_bytes * 4 // 3 + len(body.encode("utf-8")) > 900000:
            raise ValueError("documentation assets exceed package or Python transport limit")
        assets[reference] = base64.b64encode(path.read_bytes()).decode("ascii")
    return {"version": 1, "type": "termaster.node-documentation", "description": "Node documentation",
            "content": {"body": body, "fields": fields, "related": related, "guide": guide, "assets": assets}}


def describe(cls, *, checked_documentation=None):
    props = descriptors(cls, Property)
    inputs = descriptors(cls, Input)
    outputs = descriptors(cls, Output)
    if (len(inputs), len(outputs)) not in ((1, 1), (2, 2)):
        raise ValueError("Codeflow requires 1x1 or paired 2x2 ports")
    if len(inputs) == 2:
        for ports in (inputs, outputs):
            if {p.flow for p in ports.values()} != {"rx", "tx"}:
                raise ValueError("paired ports require one rx and one tx")
    handlers = handler_map(cls)
    if set(handlers) != set(inputs.values()):
        raise ValueError("each declared input requires exactly one handler")
    for _, output in handlers.values():
        if output is not None and output not in outputs.values():
            raise ValueError("handler output is not declared")
    fields = {name: prop.schema(i) for i, (name, prop) in enumerate(props.items())}
    schema = {"$schema": "http://json-schema.org/draft-07/schema#", "type": "object", "properties": {}, "required": []}
    conditions = [p.when for p in props.values() if p.when is not None]
    selector = None
    if conditions:
        selector = conditions[0].selector
        if selector not in props.values() or selector.when is not None or any(c.selector is not selector for c in conditions):
            raise ValueError("conditions require one unconditional finite selector")
        values = selector.values()
        if not values or len(values) < 2 or any(not isinstance(v, str) for v in values):
            raise ValueError("condition selector requires at least two string choices")
        if any(plain(c.value) not in values for c in conditions):
            raise ValueError("condition refers to unknown selector value")
        schema["oneOf"] = [{"title": str(v), "properties": {selector.name: {"const": v}}, "required": [selector.name]} for v in values]
    for name, prop in props.items():
        if prop.when is None:
            schema["properties"][name] = fields[name]
            schema["required"].append(name)
        else:
            branch = schema["oneOf"][selector.values().index(plain(prop.when.value))]
            branch["properties"][name] = fields[name]
            branch["required"].append(name)
    def ports(items):
        return [{"id": name, "title": p.title or name.replace("_", " ").capitalize(), "flow": p.flow or "rx", "type": "bytes"} for name, p in items.items()]
    title = getattr(cls, "_metadata", {}).get("title") or cls.__name__
    metadata = {k: v for k, v in cls.__dict__.get("_metadata", {}).items()
                if k not in ("documentation", "documentation_file", "related") and v is not None}
    for key, items in (("inputDescriptions", inputs), ("outputDescriptions", outputs)):
        hints = {p.title or name.replace("_", " ").capitalize(): p.description
                 for name, p in items.items() if p.description}
        if hints:
            metadata[key] = hints
    documentation = documentation_record(cls, props) if checked_documentation is None else checked_documentation
    return {"className": cls.__name__, "title": title, "inputs": ports(inputs), "outputs": ports(outputs),
            "documentation": documentation, "metadata": metadata,
            "schema": schema, "defaults": {name: plain(p.default) for name, p in props.items()},
            "schemaDocument": {"version": 1, "type": "termaster.settings-schema", "description": title + " configuration", "content": schema},
            "nodes": {name: {"id": n.id, "configuration": n.configuration} for name, n in descriptors(cls, Node).items()}}


def handler_map(cls):
    methods = {}
    for base in reversed(cls.__mro__):
        methods.update(vars(base))
    result = {}
    for name, method in methods.items():
        declaration = getattr(method, "_termaster_handler", None)
        if declaration:
            input, output = declaration
            if input in result:
                raise ValueError("input has multiple handlers")
            result[input] = (name, output)
    return result


def packet(value):
    if not isinstance(value, (bytes, bytearray, memoryview)):
        raise TypeError("packet must be bytes, bytearray or memoryview")
    return bytes(value)


class Context:
    def __init__(self, emit, call, log, limits):
        self._publish = emit
        self._publish_result = None
        self._rpc = call
        self._logger = log
        self._max_bytes = limits.get("maxBytes", 16 * 1024 * 1024)
        self._max_chunks = limits.get("maxChunks", 1024)
        if type(self._max_bytes) is not int or type(self._max_chunks) is not int or self._max_bytes < 0 or self._max_chunks < 1:
            raise ValueError("invalid output limits")
        self._tasks = set()
        self._stopping = False
        self._loop = None
        self._owner_thread = threading.get_ident()
        self._send_lock = threading.Lock()
        self._send_queue = deque()
        self._send_bytes = 0
        self._inflight = []
        self._deliveries = set()
        self._retained = weakref.WeakSet()
        self._waiters = deque()
        self._capacity = asyncio.Event()
        self._max_steps = limits.get("maxSteps", 1024 * 1024)
        if type(self._max_steps) is not int or self._max_steps < 1:
            raise ValueError("invalid output step limit")
        self._wake_pending = False
        self._workers = []
        self._notify = None
        self._activated = False
        self._event_budget = limits.get("eventBudget", 64)
        if type(self._event_budget) is not int or self._event_budget < 1:
            raise ValueError("invalid event budget")

    def _bind_loop(self):
        self._loop = asyncio.get_running_loop()
        self._owner_thread = threading.get_ident()

    def _activate_threads(self):
        self._activated = True
        for thread, stop in self._workers:
            thread.start()

    def create_thread(self, function):
        if self._stopping:
            raise RuntimeError("processor is stopping")
        if not callable(function):
            raise TypeError("producer must be callable")
        if threading.get_ident() != self._owner_thread:
            raise RuntimeError("create_thread requires the owner thread")
        if len(self._workers) >= min(32, self._max_chunks):
            raise ValueError("producer thread limit exceeded")
        stop = threading.Event()
        def run():
            try:
                function(stop)
            except BaseException as error:
                message = str(error)[:8192]
                try:
                    self._loop.call_soon_threadsafe(self._worker_failed, message)
                    if self._notify:
                        self._notify()
                except RuntimeError:
                    pass
        thread = threading.Thread(target=run, daemon=True)
        self._workers.append((thread, stop))
        if self._activated:
            thread.start()

    def _worker_failed(self, message):
        if not self._stopping:
            self.log(message, level="error")

    def _fits(self, size):
        return (len(self._send_queue) + len(self._inflight) < self._max_chunks
                and size <= self._max_bytes - self._send_bytes)

    def _insert(self, entry):
        current = entry[3]
        if current is not None:
            if current["closed"]:
                raise RuntimeError("packet invocation completed")
            if current["bytes"] + len(entry[1]) > self._max_bytes or current["packets"] >= self._max_steps:
                raise ValueError("packet output quota exceeded")
            current["bytes"] += len(entry[1])
            current["packets"] += 1
            current["explicit"] = True
        self._send_queue.append(entry)
        self._send_bytes += len(entry[1])

    def _send(self, output, data):
        if not isinstance(data, (bytes, bytearray, memoryview)):
            raise TypeError("packet must be bytes, bytearray or memoryview")
        size = data.nbytes if isinstance(data, memoryview) else len(data)
        owner = threading.get_ident() == self._owner_thread
        current = _current.get() if owner else None
        request = current["request"] if current is not None else 0
        with self._send_lock:
            if self._stopping or self._loop is None or self._loop.is_closed():
                return SendResult(SendStatus.Closed)
            if size > self._max_bytes:
                raise ValueError("packet exceeds output byte limit")
            if self._waiters or not self._fits(size):
                held = [result for result in self._retained if result._pending is not None]
                if len(held) >= self._max_chunks or sum(len(result._pending[1]) for result in held) + size > self._max_bytes:
                    raise ValueError("retained send limit exceeded")
                entry = (output, bytes(data), request, current)
                result = SendResult(SendStatus.WouldBlock, self, entry)
                self._retained.add(result)
                return result
            entry = (output, bytes(data), request, current)
            self._insert(entry)
            wake = not self._wake_pending
            self._wake_pending = True
        self._wake_send(owner, wake)
        result = SendResult(SendStatus.Accepted, self)
        result._origin = current
        return result

    def _retry(self, result):
        with self._send_lock:
            if self._waiters[0] is not result or not self._fits(len(result._pending[1])):
                return False
            self._insert(result._pending)
            result._pending = None
        self._drain_sends()
        return True

    def _wake_send(self, owner, wake):
        if owner:
            self._drain_sends()
        elif wake:
            self._loop.call_soon_threadsafe(self._drain_sends)
            if self._notify:
                self._notify()

    def _released(self, entry, future=None):
        with self._send_lock:
            if entry in self._inflight:
                self._inflight.remove(entry)
            self._send_bytes -= len(entry[1])
        if entry[3] is not None and future in entry[3]["pending"]:
            entry[3]["pending"].remove(future)
        if future is not None and not future.cancelled():
            error = future.exception()
            if error is not None:
                if entry[3] is not None and not entry[3]["errors"]:
                    entry[3]["errors"].append(error)
                self.log(str(error), level="error")
        self._capacity.set()
        self._drain_sends()

    def _drain_sends(self):
        blocked_ports = {entry[0] for entry in self._inflight}
        for _ in range(self._event_budget):
            with self._send_lock:
                if self._stopping:
                    self._wake_pending = False
                    return
                entry = next((item for item in self._send_queue if item[0] not in blocked_ports), None)
                if entry is None:
                    self._wake_pending = False
                    return
                self._send_queue.remove(entry)
                self._inflight.append(entry)
            output, data, request, current = entry
            try:
                final = current is not None and current.get("single_result", False)
                publisher = self._publish_result if final else self._publish
                future = publisher(output, data, request)
                if final:
                    current["delegated"] = True
                if future is not None:
                    if not asyncio.isfuture(future):
                        raise TypeError("output publisher must return None or a Future")
                    self._deliveries.add(future)
                    future.add_done_callback(self._deliveries.discard)
                    if current is not None:
                        current["pending"].append(future)
                    future.add_done_callback(lambda done, item=entry: self._released(item, done))
                    blocked_ports.add(output)
                else:
                    with self._send_lock:
                        self._inflight.remove(entry)
                        self._send_bytes -= len(data)
                    self._capacity.set()
            except BaseException as error:
                with self._send_lock:
                    self._inflight.remove(entry)
                    self._send_bytes -= len(data)
                if current is not None:
                    current["errors"].append(error)
                self.log(str(error), level="error")
                self._capacity.set()
        with self._send_lock:
            pending = any(item[0] not in blocked_ports for item in self._send_queue)
            if not pending:
                self._wake_pending = False
        if pending:
            self._loop.call_soon(self._drain_sends)

    async def _flush(self, current):
        while True:
            with self._send_lock:
                if not any(entry[3] is current for entry in self._send_queue) and not current["pending"]:
                    break
            pending, current["pending"] = current["pending"], []
            if len(pending) == 1:
                # The release callback was registered before this waiter. It
                # records any error and returns credit before the task resumes.
                # Avoid an extra event-loop turn for a single acknowledgement.
                try:
                    await pending[0]
                except Exception as error:
                    if not current["errors"]:
                        current["errors"].append(error)
            elif pending:
                results = await asyncio.gather(*pending, return_exceptions=True)
                current["errors"].extend(item for item in results if isinstance(item, BaseException))
            else:
                self._capacity.clear()
                await self._capacity.wait()
        if current["errors"]:
            raise current["errors"][0]

    @property
    def currentpacket(self):
        current = _current.get()
        return None if current is None else MappingProxyType({"request": current["request"], "port": current["port"], "data": current["data"]})

    @property
    def cancelled(self):
        return self._stopping

    def log(self, message, *, level="info"):
        self._logger(str(level), str(message)[:8192])

    def create_task(self, awaitable):
        if self._stopping:
            if inspect.iscoroutine(awaitable):
                awaitable.close()
            raise RuntimeError("processor is stopping")
        async def owned():
            token = _current.set(None)
            try:
                return await awaitable
            finally:
                _current.reset(token)
        task = asyncio.create_task(owned())
        self._tasks.add(task)
        def finished(task):
            self._tasks.discard(task)
            if not task.cancelled() and task.exception() is not None:
                self.log(str(task.exception()), level="error")
        task.add_done_callback(finished)
        return task

    def timer(self, delay, callback, *, repeat=False):
        if not isinstance(delay, (int, float)) or not math.isfinite(delay) or delay <= 0:
            raise ValueError("timer delay must be finite and positive")
        async def run():
            while True:
                await asyncio.sleep(delay)
                value = callback()
                if inspect.isawaitable(value):
                    await value
                if not repeat:
                    return
        return self.create_task(run())

    async def _call(self, node, data, port):
        if self._stopping:
            raise RuntimeError("processor is stopping")
        if type(port) is not int or port < 0 or port > 1:
            raise ValueError("child port must be 0 or 1")
        if len(data) > self._max_bytes:
            raise ValueError("child input exceeds byte limit")
        return await self._rpc(node, data, port)

    async def close(self):
        with self._send_lock:
            self._stopping = True
            for result in self._retained:
                result._pending = None
            self._send_queue.clear()
            self._send_bytes = sum(len(item[1]) for item in self._inflight)
        self._capacity.set()
        for future in list(self._deliveries):
            future.cancel()
        for entry in self._inflight:
            current = entry[3]
            if current is not None:
                for future in current["pending"]:
                    future.cancel()
        for thread, stop in self._workers:
            stop.set()
        for thread, stop in self._workers:
            if thread.ident is not None:
                await asyncio.to_thread(thread.join)
        tasks = list(self._tasks)
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)


class Processor:
    def __init__(self, *, parameters=None, directory=".", context=None):
        describe(type(self))
        handlers = handler_map(type(self))
        self._input_handlers = tuple(handlers[port] for port in descriptors(type(self), Input).values())
        parameters = parameters or {}
        props = descriptors(type(self), Property)
        unknown = set(parameters) - set(props)
        if unknown:
            raise ValueError(f"unknown parameters: {sorted(unknown)}")
        self._configuration = MappingProxyType({name: p.validate(parameters.get(name, p.default), directory) for name, p in props.items()})
        self.ctx = context

    def start(self):
        pass

    def stop(self):
        pass

    async def _invoke(self, port, data, request):
        if type(port) is not int or port < 0 or port >= len(self._input_handlers):
            raise ValueError("invalid input port")
        method, output = self._input_handlers[port]
        current = {"request": request, "port": port, "data": packet(data), "explicit": False, "packets": 0, "pending": [], "errors": [], "bytes": 0, "closed": False}
        token = _current.set(current)
        try:
            result = getattr(self, method)(current["data"])
            if isinstance(result, SendResult):
                raise TypeError("send result cannot be returned by a handler")
            if inspect.isawaitable(result):
                result = await result
            if result is not None:
                if current["explicit"]:
                    raise ValueError("handler cannot mix explicit output and returned packets")
                if output is None:
                    raise ValueError("returned packets require a declared handler output")
                values = result if isinstance(result, (list, tuple)) else [result]
                if len(values) > self.ctx._max_chunks:
                    raise ValueError("packet output quota exceeded")
                values = [packet(value) for value in values]
                if sum(map(len, values)) > self.ctx._max_bytes - current["bytes"] or len(values) > self.ctx._max_steps - current["packets"]:
                    raise ValueError("packet output quota exceeded")
                # The native receiver can finish a single returned packet on
                # admission. It still owes credit before reusing the capacity.
                current["single_result"] = len(values) == 1 and self.ctx._publish_result is not None
                for value in values:
                    await self.ctx._send(output, value)
        finally:
            try:
                if not current.get("delegated") and not self.ctx._stopping and not asyncio.current_task().cancelling():
                    await self.ctx._flush(current)
            finally:
                current["closed"] = True
                _current.reset(token)
        return current.get("delegated", False)
