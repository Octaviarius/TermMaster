"""Compile and run trusted compiled-help examples with bounded synthetic fixtures.

Each Markdown Python fence runs in a separate process with a wall-clock timeout.
No user code, package installation, devices or external network are involved.
"""
import asyncio
import inspect
import json
import os
import tempfile
from pathlib import Path
import re
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[3]
HELP = ROOT / "src" / "PythonProcessor" / "Help"
sys.path.insert(0, str(ROOT / "src" / "PythonProcessor" / "Runtime"))
from termaster import Input, Processor, Property
from termaster.Sdk import ChildPacket, Context, Output, describe, descriptors


def blocks(path):
    return re.findall(r"^```python\r?\n(.*?)^```\s*$", path.read_text(encoding="utf-8"), re.M | re.S)


async def maybe(value):
    if inspect.isawaitable(value):
        return await value
    return value


async def exercise(filename, index):
    source = blocks(HELP / filename)[index]
    scope = {"__name__": "help_example"}
    exec(compile(source, filename, "exec"), scope)
    cls = scope["Codeflow"]
    assert issubclass(cls, Processor)
    assert cls.__init__ is Processor.__init__
    description = describe(cls)
    outputs = list(descriptors(cls, Output).values())
    published = []
    logs = []
    child_calls = []

    async def child(node, data, port):
        child_calls.append((node.id, data, port))
        assert len(data) < 65536
        if node.id == "native.hex-encoder":
            return [ChildPacket(data.hex().encode("ascii"), 0)]
        if node.id == "native.pacer":
            assert node.configuration == {"byteDelayMs": 10}
            return [ChildPacket(data, 0)]
        assert node.id == "workspace.my-paired-lineflow"
        return [ChildPacket(data, port)]

    context = Context(lambda output, data, request: published.append((outputs.index(output), data, request)),
                      child, lambda level, message: logs.append((level, message)),
                      {"maxBytes": 65536, "maxChunks": 1024})
    context._bind_loop()
    instance = cls(context=context, directory=str(ROOT))
    await maybe(instance.start())
    context._activate_threads()

    async def invoke(data, port=0):
        published.clear()
        await instance._invoke(port, data, 17)
        assert all(request == 17 for _, _, request in published)
        return [(p, d) for p, d, _ in published]

    try:
        if filename == "Authoring.md":
            if index == 0:
                assert await invoke(b"\0\xff") == [(0, b"RX: \0\xff")]
                assert await invoke(b"") == [(0, b"RX: ")]
            elif index == 1:
                assert await invoke(b"\0\xff") == [(0, b""), (0, b"\0\xff")]
                assert await invoke(b"") == [(0, b""), (0, b"")]
            else:
                for _ in range(100):
                    if published:
                        break
                    await asyncio.sleep(0.001)
                assert published == [(0, b"tick", 0)]
                assert await invoke(b"ignored") == []
        elif filename == "Quickstart.md":
            assert await invoke(b"\0\xff") == [(0, b"\0\xff")]
            assert await invoke(b"") == [(0, b"")]
            configured = cls(parameters={"prefix": "RX:"}, context=context)
            published.clear()
            await configured._invoke(0, b"hello", 17)
            assert published == [(0, b"RX:hello", 17)]
        elif filename == "Paired.md":
            for port in (0, 1):
                assert await invoke(b"\0\xff", port) == [(port, b"\0\xff")]
                assert await invoke(b"", port) == [(port, b"")]
            assert [p["flow"] for p in description["inputs"]] == ["rx", "tx"]
        elif filename == "Properties.md":
            assert await invoke(b"\0\xff") == [(0, b"\0\xff")]
            assert instance.source == ROOT / "input.bin"
            assert instance.encoding.value == "hex"
            schema = description["schema"]["properties"]
            assert schema["style"]["x-widget-options"]["variantTitles"] == {"compact": "Compact view", "wide": "Wide view"}
            assert schema["note"]["readOnly"]
            disabled = cls(parameters={"enabled": False}, context=context)
            published.clear()
            await disabled._invoke(0, b"x", 17)
            assert not published
        elif filename == "Conditions.md":
            assert await invoke(b"\0") == [(0, b"RX:\0")]
            plain = cls(parameters={"mode": "plain", "prefix": "retained"}, context=context)
            published.clear()
            await plain._invoke(0, b"\0", 17)
            assert published == [(0, b"\0", 17)]
            assert plain.prefix == "retained"
        elif filename == "Packets.md":
            assert await invoke(b"\0\xff") == [(0, b""), (0, b"\0\xff")]
            assert await invoke(b"") == [(0, b""), (0, b"")]
            if index == 0:
                assert await invoke(b"drop") == []
        elif filename == "Lifecycle.md":
            assert await invoke(b"\0") == [(0, b"\0")]
            await asyncio.sleep(0.03)
            assert instance.count == 1
            assert any(message == "Timer fired" for _, message in logs)
            assert context._tasks
        elif filename == "Children.md":
            if index == 0:
                assert await invoke(b"\0\xff") == [(0, b"00ff")]
                assert [call[0] for call in child_calls] == ["native.hex-encoder", "native.pacer"]
            else:
                for port in (0, 1):
                    assert await invoke(b"\0\xff", port) == [(port, b"\0\xff")]
                assert [call[2] for call in child_calls] == [0, 1]
        elif filename == "Recipes.md":
            if index == 0:
                assert await invoke(b"a\0") == []
                assert await invoke(b"b\n") == [(0, b"a\0b\n")]
                assert await invoke(b"x\ny\n") == [(0, b"x\n"), (0, b"y\n")]
                assert await invoke(b"") == []
                await invoke(b"a" * instance.limit)
                try:
                    await invoke(b"!")
                except ValueError as error:
                    assert "buffer limit" in str(error)
                else:
                    raise AssertionError("unbounded recipe buffer")
                assert not instance.pending
            else:
                assert await invoke(b"\0\xff") == [(0, b"00 FF")]
                assert await invoke(b"") == [(0, b"")]
        else:
            raise AssertionError("Add explicit behavior checks for new example " + filename)
    finally:
        await context.close()
        await maybe(instance.stop())
        assert context.cancelled
        assert not context._tasks
    if filename == "Lifecycle.md":
        messages = [message for _, message in logs]
        assert "Background task drained" in messages
        assert "Stopped after 1 packets" in messages


class HelpExamplesTests(unittest.TestCase):
    def test_documented_signatures_match_sdk(self):
        for cls, page in ((Property, "Properties.md"), (Input, "Packets.md"), (Output, "Packets.md")):
            with self.subTest(api=cls.__name__):
                text = (HELP / page).read_text(encoding="utf-8")
                declaration = re.search(r"\b" + cls.__name__ + r"\([^)]*\)", text)
                self.assertIsNotNone(declaration)
                expected = cls.__name__ + str(inspect.signature(cls)).replace("<class 'bytes'>", "bytes")
                self.assertEqual(" ".join(declaration.group().split()), expected)
        rows = set(re.findall(r"^\| `(\w+)` \|", (HELP / "Properties.md").read_text(encoding="utf-8"), re.M))
        self.assertNotIn("help", rows)
        self.assertTrue({"description", "documentation", "max_length"} <= rows)

    def test_shipped_topics_and_headings(self):
        topics = {}
        for manifest in (ROOT / "src").glob("*/Help/manifest.json"):
            for topic in json.loads(manifest.read_text(encoding="utf-8"))["content"]["topics"]:
                self.assertNotIn(topic["id"], topics)
                topics[topic["id"]] = manifest.parent / topic["file"]
        baseline = ROOT / "tools/tests/Help/NodeBaseline.json"
        available = set(topics) | {"processor." + key for key in json.loads(baseline.read_text(encoding="utf-8"))}
        for key, path in topics.items():
            article = path.read_text(encoding="utf-8")
            self.assertNotRegex(article, r"(?im)^\s*(?:\x60{3,}|[\x7e]{3,})\s*mermaid\b|^diagram source\s*\(", key)
            text = re.sub(r"^```.*?^```", "", article, flags=re.M | re.S)
            self.assertNotRegex(text, r"\S +## +\w", key)
            for target in re.findall(r"\]\(help:([^)#]+)", text):
                self.assertIn(target, available, key)

    def test_widget_catalog_covers_settings_descriptors(self):
        core = ROOT / "src/Core/Help"
        catalog = (core / "Widgets.md").read_text(encoding="utf-8")
        editors = (core / "WidgetPlugins.md").read_text(encoding="utf-8")
        covered = set(re.findall(r"^\| \x60(\w+)\x60 \|", editors, re.M))
        topics = json.loads((core / "manifest.json").read_text(encoding="utf-8"))["content"]["topics"]
        for topic in topics:
            if topic["id"].startswith("widget."):
                self.assertIn("(help:" + topic["id"] + ")", catalog)
                covered.add(topic["id"].split(".", 1)[1])
        for path in (ROOT / "src").glob("*/*/*.yaml"):
            text = path.read_text(encoding="utf-8")
            for widget in re.findall(r"\bx-widget:\s*([\w.-]+)", text):
                self.assertIn(widget, covered, str(path))

    def test_all_python_fences_compile_and_run(self):
        count = 0
        for path in sorted(HELP.glob("*.md")):
            for index, source in enumerate(blocks(path)):
                with self.subTest(page=path.name, example=index):
                    compile(source, path.name, "exec")
                    result = subprocess.run([sys.executable, "-B", str(Path(__file__).resolve()),
                                             "--example", path.name, str(index)],
                                            capture_output=True, text=True, timeout=10)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                count += 1
        self.assertGreaterEqual(count, 10)

    def test_offline_authoring_verification_script(self):
        markdown = (HELP / "Authoring.md").read_text(encoding="utf-8-sig")
        scripts = re.findall(r"^```text\r?\n(.*?)^```\s*$", markdown, re.M | re.S)
        verification = next(source for source in scripts if source.startswith("from pathlib import Path"))
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / "Prefix.py").write_text(blocks(HELP / "Authoring.md")[0], encoding="utf-8")
            (path / "Verify.py").write_text(verification, encoding="utf-8")
            environment = dict(os.environ)
            environment["PYTHONPATH"] = str(ROOT / "src" / "PythonProcessor" / "Runtime")
            result = subprocess.run([sys.executable, "-B", "-P", str(path / "Verify.py")],
                                    env=environment, capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_manifest_previews_match_real_sdk(self):
        manifest = json.loads((HELP / "manifest.json").read_text(encoding="utf-8"))
        self.assertLess((HELP / "manifest.json").stat().st_size, 256 * 1024)
        topics = manifest["content"]["topics"]
        ids = {topic["id"] for topic in topics}
        self.assertEqual(len(ids), len(topics))
        self.assertEqual(manifest["content"]["category"], "Development")
        preview_count = 0
        for topic in topics:
            self.assertTrue((HELP / topic["file"]).is_file())
            self.assertTrue(not topic["parent"] or topic["parent"] in ids)
            preview = topic.get("preview")
            if preview:
                self.assertLess(len(json.dumps(preview).encode()), 64 * 1024)
                scope = {}
                exec(compile(preview["code"], topic["file"], "exec"), scope)
                actual = describe(scope["Codeflow"])
                self.assertEqual(preview["schema"], actual["schema"])
                self.assertEqual(preview["values"], actual["defaults"])
                self.assertEqual(preview["language"], "python")
                self.assertIn(preview["code"].strip(), blocks(HELP / topic["file"])[0])
                preview_count += 1
            for target in re.findall(r"\]\(([^)]+)\)", (HELP / topic["file"]).read_text(encoding="utf-8")):
                if target.startswith("help:processing.codeflow"):
                    self.assertIn(target[5:], ids)
                elif not target.startswith("help:"):
                    self.assertTrue((HELP / target).is_file(), target)
        self.assertGreaterEqual(preview_count, 3)
        for asset in manifest["content"]["assets"]:
            self.assertTrue((HELP / asset).is_file())


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "--example":
        asyncio.run(asyncio.wait_for(exercise(sys.argv[2], int(sys.argv[3])), timeout=5))
    else:
        unittest.main()
