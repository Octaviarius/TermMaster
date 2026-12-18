# Lineflow node documentation

The [roadmap](roadmap.md#node-documentation) tracks delivery. See
[Help verification](help-system.md) for coverage and limitations of the
[graphical reference](help-system.md#help-9-graphical-node-reference).

## Ownership

The node class owns its documentation. Registration or Check produces an
immutable description. Help combines it with ports, settings and occurrence
metadata. A node with no authored Markdown still gets a complete generated
reference. Authors never have to register a second copy of the node, write a
manifest entry per node or keep a separate table of defaults in sync.

| Source | Authority |
| --- | --- |
| Catalog and SDK descriptor | Stable ID, display name, summary, group, icon, author, version, port names and directions |
| Settings schema | Field keys, paths, titles, short descriptions, groups, order, defaults, types, choices, constraints and conditions |
| Documentation | Usage, examples, diagrams, field notes, failure cases, related nodes and optional guide link |
| Registry occurrence expansion | Child paths, checked inline schemas and repeated instance identity |

Documentation must never change execution, graph validity, instance construction,
settings defaults, saved values or packet boundaries. Reading Help must never
start a processor, import Python, execute user code or connect a device.

## Authoring API

Use the existing static C++ builder and the Python class decorator. The
following declarations extend the [C++ SDK](cpp-node-sdk.md) and
[Python SDK](python-and-codecs.md). All documentation fields are optional.

| Meaning | C++ | Python |
| --- | --- | --- |
| Short plain text for catalog and heading | `.description(text)` | `description=text` |
| Markdown body | `.documentation(markdown)` | `documentation=markdown` or class docstring |
| UTF-8 Markdown source | `.documentationFile(path)` | `documentation_file=path` |
| Separate authored guide, by topic ID | `.help(topicId)` | `help_topic=topic_id` |
| Related catalog IDs, in display order | `.related({"id"})` | `related=["id"]` |
| Attribution and presentation | `.author()`, `.version()`, `.icon()`, `.group()` with values | `author=`, `version=`, `icon=`, `group=` |
| Port hint | `node.input(...).description(text)` or `node.output(...).description(text)` | `Input(description=text)` or `Output(description=text)` |
| Short property hint | `.description(text)` | `Property(..., description=text)` |
| Longer property notes | `.documentation(markdown)` | `Property(..., documentation=markdown)` |

### Upgrade an existing node

Keep C++ node `.help()` for a guide topic ID. Replace Python decorator and
property `help=` with `description=` and C++ property `.help(text)` with
`.description(text)`. Rebuild plugins with the exported SDK. Recheck Python
sources and publish the checked revision. Existing user sources and workspace
documents are never rewritten automatically.

### C++ example

Inside the existing Prefix class, with its handler and members unchanged:

```cpp
static void describe(lf::NodeType<Prefix>& node)
{
    node.id("example.prefix")
        .name("Add prefix")
        .group("Text")
        .description("Prepend UTF-8 text to every packet.")
        .documentationFile("Help/Prefix.md")
        .related({"native.hex-encoder"});

    node.input("incoming", &Prefix::process).returns(&Prefix::_outgoing);
    node.output("outgoing", &Prefix::_outgoing);
    node.property("prefix", &Prefix::_prefix)
        .title("Prefix").group("Format").defaultValue("RX: ").maxLength(256)
        .description("Text inserted before the payload.")
        .documentation("Use an empty string to pass the payload unchanged.");
}
```

For a short article use `.documentation("Each packet gets its own prefix.")`
instead of the file declaration.
List `DOCUMENTATION Help/Prefix.md Help/Images/Prefix.png` in
`termaster_add_nodes` when the article uses that image. Paths are relative
to the plugin directory at registration and image links are relative to the
article. The generated adapter receives the plugin root from the loader.
No temporary processor, macro or generated class is required.

### Python example

```python
from termaster import Input, Output, Processor, Property, handles, processor

@processor(title="Add prefix", group="Text",
           description="Prepend UTF-8 text to every packet.",
           related=["native.hex-encoder"])
class Prefix(Processor):
    """## Usage

    Each packet gets its own prefix. Payload bytes are preserved.

    ## Example

    With the default prefix, input `41 00` produces `52 58 3A 20 41 00`.
    """
    incoming = Input()
    outgoing = Output()
    prefix = Property(str, default="RX: ", max_length=256, title="Prefix",
                      group="Format", description="Text inserted before the payload.",
                      documentation="Use an empty string to pass the payload unchanged.")

    @handles(incoming, output=outgoing)
    def process(self, data):
        return self.prefix.encode("utf-8") + data
```

An explicit body or file overrides the class's own docstring. Use Python
docstring indentation cleanup. Ignore inherited and module docstrings.
Explicit inline and file sources are mutually exclusive. Reject conflicting
declarations with a diagnostic identifying the node and source. If no body
exists, including when docstrings have been stripped, use the generated page.
Inline editor snippets without a module root support embedded text only.

## Article layout

Preserve the HELP-9 desktop layout. Show name, catalog ID and summary first.
The default body order is diagram, authored introduction, interactive
parameters, remaining sections, related nodes, guide link, attribution.
The introduction includes opening paragraphs and a leading `## Usage`
section through the next level-two heading. If another heading comes first,
place it after the parameters. Start authored sections at level two.

The diagram shows the actual port names and topology. Duplex nodes show Rx
down and Tx up. The left pane lists grouped fields with display defaults.
Selection updates the right pane with title, stored key, description, type,
default, constraints, conditions, longer notes and a YAML example when
available. Keep machine values distinct from captions. Preserve occurrence
paths for repeated children and use the owning child's notes. Hide empty
rows and present an explicit empty state for nodes without parameters.
Stack the panes at narrow widths.

### Optional layout directives

Recognize a directive only as a standalone top-level paragraph outside
code, quotations, lists and tables. No arbitrary expressions or recursive
substitution. A directive moves its default section or requests an optional
one. Render each at most once.

| Directive | Result when present | If omitted |
| --- | --- | --- |
| `{{node.diagram}}` | Graphical block | Before the introduction |
| `{{node.parameters}}` | Interactive property list and details | After the introduction |
| `{{node.inputs}}` | Input names, direction and supplied descriptions | Diagram only |
| `{{node.outputs}}` | Output names, direction and supplied descriptions | Diagram only |
| `{{node.configuration}}` | YAML from declared, non-sensitive active defaults | Individual field examples only |
| `{{node.related}}` | Links resolved from related IDs | End of body if populated |

Example `Help/Prefix.md` shared by file-backed C++ and Python recipes:

```markdown
{{node.diagram}}

## Usage

Label each packet before it enters the next operation.

![Prefix operation](Images/Prefix.png)

{{node.parameters}}

## Example

| Input (hex) | Output (hex) |
| --- | --- |
| 41 00 | 52 58 3A 20 41 00 |

{{node.configuration}}

See [Lineflow](help:processing.lineflow).
```

Reserve the heading, ID and attribution for the host. Unknown or repeated
directives produce a diagnostic. In a tolerant reader retain the first valid
placement and show unknown directives literally. Field notes allow ordinary
Markdown without layout directives. Keep Ctrl+F, zoom, keyboard selection,
history and links functional across authored and generated sections.

## Storage and delivery

Use one versioned, language-neutral documentation record. Normalize to
`version: 1`, `type: termaster.node-documentation`, a short `description` and
`content`. The catalog owns the association with the node ID. Content holds
the resolved Markdown body, field notes keyed by stable property key, ordered
related IDs, optional guide ID and an asset index with package-local references.
The keys are `body` (string), `fields` (string map), `related` (array of
catalog IDs), `guide` (topic ID or empty string) and `assets` (relative
image names mapped to Base64 strings). See the [shared record](../tools/tests/Help/NodeGolden.json).
Keep asset bytes in the owning bounded package or snapshot. Never store file
handles, plugin callbacks, live editor state or machine-specific paths.
Reject dangling field keys and invalid identifiers. Deduplicate related IDs
in order, omit self-links and show unavailable targets as plain text.

| Route | Capture point | Reader |
| --- | --- | --- |
| Built-in C++ | HelpCompiler reads registered static descriptors at build time | Compiled QCH and native node view |
| C++ plugin | Package declared files with the plugin, resolve at registration while the owner is loaded | Owned snapshot with optional QCH guide |
| Python module | Check resolves source and assets, Apply publishes the checked revision atomically | Registry snapshot, including after reload |
| Inline Python | Last successful Check or template descriptor | F1 on the occurrence, isolated draft |
| Composite | Selection resolves bounded child metadata by instance path | Grouped reference without constructing children |

Keep the topic ID `processor.<catalog-id>`. A separate guide never replaces
the node page. Packaging must include authored prose and a readable static
fallback for Qt Help search and external QCH readers. Keep only bounded
references in navigation metadata. Live-only articles use Contents, F1 and
local find. Global indexing of changing workspace content is outside this
revision. Dispose of stale snapshots on replacement, removal or workspace
closure. Do not retain plugin leases solely for documentation.

## Validation and release criteria

- Resolve local Markdown under an explicit module root, never the process
  working directory. Allow owner-scoped Qt resources for native modules.
  Resolve image paths relative to their article. Reject traversal, escaping
  symlinks, network paths, undeclared resources and automatic external loads.
  Use the existing Help image policy and explicit external-link handling.
- Enforce [Help limits](help-system.md#sources-compilation-and-presentation)
  before allocation and after expansion. Limit combined authored text per
  node to 256 KiB UTF-8, bound assets by the enclosing package and retain
  stricter transport, schema and generated-page limits. No script execution,
  raw HTML, active SVG content or remote rendering. Exclude credentials,
  password defaults, session data and live configuration from examples.
- Fail shipped documentation validation on broken links, assets, malformed
  directives or unresolved field references. For external content report
  actionable diagnostics and preserve the generated reference. An invalid
  update must not overwrite the last valid published snapshot.
- Every shipped catalog entry needs a useful summary, usage, a reproducible
  packet example and applicable limitations or failure behavior. Every
  configurable field needs a short description. Add longer notes where a
  setting changes buffering, timing, validation or other fields. Shared
  family prose is allowed when each shape has correct ports and examples.
- Test parity of normalized records, binary examples, disabled providers,
  reload, repeated children, unavailable documentation, dark/light palettes,
  narrow layouts, 100% and 200% scale. Compare runtime catalog IDs, settings
  paths, defaults and packet traces against the pre-change baseline.
