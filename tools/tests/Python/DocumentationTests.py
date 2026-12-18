"""Documentation metadata is captured without processor construction."""
import base64
import json
import tempfile
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "src/PythonProcessor/Runtime"))
from termaster import Input, Output, Processor, Property, handles, processor
from termaster.Sdk import describe
from termaster.PacketRunner import PacketRunner

class DocumentationTests(unittest.TestCase):
    def node(self, **metadata):
        @processor(**metadata)
        class Example(Processor):
            """## Usage

            Preserve each packet.
            """
            incoming = Input(description="Packet from the wire")
            outgoing = Output(title="Result", description="Processed bytes")
            value = Property(str, default="", description="Prefix", documentation="Long notes")
            @handles(incoming, output=outgoing)
            def process(self, data): return data
        return Example

    def test_record(self):
        descriptor = describe(self.node(related=["native.gate", "native.gate"]))
        self.assertEqual(descriptor["metadata"]["inputDescriptions"], {"Incoming": "Packet from the wire"})
        self.assertEqual(descriptor["metadata"]["outputDescriptions"], {"Result": "Processed bytes"})
        record = descriptor["documentation"]
        self.assertEqual(record["content"]["body"], "## Usage\n\nPreserve each packet.")
        self.assertEqual(record["content"]["fields"], {"value": "Long notes"})
        self.assertEqual(record["content"]["related"], ["native.gate"])

    def test_conflict_and_inline_files(self):
        for metadata in ({"documentation": "body", "documentation_file": "x.md"},
                         {"documentation_file": "x.md"}, {"documentation": "x" * 262145}):
            with self.assertRaises(ValueError): describe(self.node(**metadata))

    def test_file_snapshot_and_shared_golden(self):
        with tempfile.TemporaryDirectory() as directory:
            article = Path(directory) / "Node.md"
            article.write_text("## Usage\nPreserve payload bytes.", encoding="utf-8")
            cls = self.node(documentation_file="Node.md", help_topic="guide.prefix",
                            related=["test.reverse", "test.reverse"])
            cls.value.documentation = None
            cls._documentation_root = directory
            record = describe(cls)["documentation"]
            golden = Path(__file__).resolve().parents[1] / "Help/NodeGolden.json"
            self.assertEqual(record, json.loads(golden.read_text(encoding="utf-8")))
            article.unlink()
            self.assertEqual(describe(cls, checked_documentation=record)["documentation"], record)
            with self.assertRaises(FileNotFoundError):
                describe(cls)
            for path in ("../Node.md", "C:/Node.md", "//share/docs.md"):
                unsafe = self.node(documentation_file=path)
                unsafe._documentation_root = directory
                with self.assertRaises(ValueError):
                    describe(unsafe)

    def test_stripped_docstring_and_layout(self):
        cls = self.node()
        cls.__doc__ = None
        self.assertEqual(describe(cls)["documentation"]["content"]["body"], "")
        body = "~~~text\n{{node.unknown}}\n~~~\n\n{{node.inputs}}"
        self.assertEqual(describe(self.node(documentation=body))["documentation"]["content"]["body"], body)
        for bad in ("{{node.unknown}}", "{{node.inputs}}\n\n{{node.inputs}}"):
            with self.assertRaisesRegex(ValueError, "node directive"):
                describe(self.node(documentation=bad))
        with self.assertRaises(ValueError):
            describe(self.node(related="native.gate"))

    def test_relative_image_snapshot(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory) / "Help"
            folder.mkdir()
            image = folder / "Preview.png"
            data = (Path(__file__).resolve().parents[3] / "src/Core/Help/Images/NodeDocumentation.png").read_bytes()
            image.write_bytes(data)
            article = folder / "Node.md"
            article.write_text("![Preview](Preview.png)", encoding="utf-8")
            cls = self.node(documentation_file="Help/Node.md")
            cls._documentation_root = directory
            record = describe(cls)["documentation"]
            image.unlink()
            self.assertEqual(base64.b64decode(record["content"]["assets"]["Preview.png"]), data)
            for path in ("../Preview.png", "https://example.invalid/icon.png", "active.svg"):
                article.write_text(f"![Bad]({path})", encoding="utf-8")
                with self.assertRaises(ValueError):
                    describe(cls)

    def test_runner_uses_module_directory(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "helper.py").write_text("prefix = b'>'", encoding="utf-8")
            article = root / "Help" / "Example.md"
            article.parent.mkdir()
            article.write_text("## Usage\n\nMark packets.", encoding="utf-8")
            module = root / "Example.py"
            module.write_text("""from termaster import Input, Output, Processor, handles, processor
from .helper import prefix

@processor(documentation_file="Help/Example.md")
class Example(Processor):
    incoming = Input()
    outgoing = Output()

    @handles(incoming, output=outgoing)
    def process(self, data):
        return prefix + data
""", encoding="utf-8")
            with PacketRunner(module) as runner:
                self.assertEqual(runner.packet(b"A\x00"), [(0, b">A\x00")])

    def test_removed_alias(self):
        with self.assertRaises(TypeError): processor(help="old")
        with self.assertRaises(TypeError): Property(str, help="old")

if __name__ == "__main__": unittest.main()
