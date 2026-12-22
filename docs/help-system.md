# Contextual help and third-party notices

The [node documentation specification](node-documentation.md) defines the
planned authoring API and delivery rules for the next SDK revision.

Status: HELP-1 supplies compiled offline module help; HELP-3 adds the grouped reference, Codeflow manual and interactive widget catalogue.

## Sources, compilation and presentation

Each module owns `Help/manifest.json`, Markdown topics and declared local images.
The version 1 `termaster.help` JSON envelope contains `content/topics` entries
with stable `id`, `title`, optional `parent`, optional `category` and relative `file`, plus an optional
`content/assets` list. Paths cannot escape the source root, including through
symlinks. Source assembly is bounded to 1,024 entries and 16 MiB; individual pages
are limited to 256 KiB. Topic IDs are independent of titles and file names.

`HelpCompiler` converts Markdown through Qt QTextDocument, appends parameter
references from exact SettingsSchema descriptors and emits HTML plus a Qt Help
project. `qhelpgenerator` compiles that project into `.qch`. Native processor pages
come from registered metadata without constructing processors. Descriptions,
defaults, types, required flags, groups, discriminator variants, enum values and
bounds are generated rather than maintained in separate handwritten tables.
Markdown supplies text, tables, code, links and declared images. Inline HTML and
resource retrieval during conversion are disabled; compiled page/image links are
validated.

`termaster_compile_help` in `cmake/Help.cmake` is the shared build entry point.
The application ships `help/Termaster.qch`; each terminal plugin ships its own
`help/<Module>.qch` adjacent to its library. Only compiled packages are required
at runtime. No dependency or documentation download occurs during configuration.
The exported PluginApi SDK contains the help compiler and CMake helper for
independently built plugins. Doxygen remains an optional separate API workflow;
it is not needed to build or read the packaged user/developer help.

App owns HelpController, the Help menu command and the help window. Core's
HelpBrowser uses QHelpEngine, a grouped native QTreeWidget, Qt Help Search and QTextBrowser,
without WebEngine, a custom full-text index or a database service. Qt Help's
collection and search files live in an owned temporary directory. Full-text
indexing is local and asynchronous; page Find and Back/Forward use native Qt
text navigation. Opening a page never connects devices, instantiates processors
or applies settings.

```mermaid
flowchart LR
    M[Module Markdown, manifest and images] --> C[HelpCompiler]
    S[Exact settings and native processor schemas] --> C
    C --> H[HTML and Qt Help project]
    H --> G[qhelpgenerator]
    G --> P[Compiled .qch package]
    P --> E[Qt Help engine and native search]
    E --> V[QTextBrowser]
    F[F1 context] --> V
```

## Context and package lifecycle

F1 and native Help buttons resolve the selected settings page/field or Lineflow
node, including nested linked operations and palette selections. Native nodes
open `processor.<catalog-id>`; a provider can set `Type.editor["helpTopic"]` to
its authored topic ID for a separate guide link. Settings and private runtime definitions can render a
schema-derived page on demand when no compiled topic exists. This fallback does
not publish workspace processors or modify drafts. Explicit shortcut assignments
for Help.Contents remain editable; its default is F1.

Plugin JSON metadata declares `"help":"help/Module.qch"`. App reads it without
calling QPluginLoader::instance, so installed disabled plugins remain documented.
The help path must remain within the plugin library directory. Disappearing or
replaced packages are reconciled through the plugin catalog notifications.

HelpBrowser creates a bounded, atomic copy of each QCH before registration.
SQLite readers and index workers therefore do not hold module files. No factory,
callback, resource pointer or provider lease is retained. Removing a package
removes its live index/contents entries while an already displayed document stays
readable with an unavailable-provider notice. Help search workers are cancelled
and drained before temporary files are destroyed. Compiled packages are limited
to 64 MiB each and 128 active/retiring snapshots; generated pages and topic-identifier mappings also
have explicit bounds. File/network/data/script resource loading is denied;
external HTTP(S) links are emitted only after an explicit click.

## Developer tutorial and reproducible verification

The packaged `developer.processor` topic explains the complete sample in
`examples/ProcessorPlugin`. It implements the public Processor contract, a schema
with useful defaults, hosted registration, rejection and cancellation, an isolated
SHARED target and correct unload handling. The plugin links Qt and the public SDK;
only its integration test links Core. `ProcessorTutorialTests` exercises real
PluginManager discovery, disabled metadata, registration, binary/empty packets,
limits, prepared/live leases and final unload with synthetic input.

Enable `TERMASTER_BUILD_HELP_TESTS=ON`. The targets are HelpSourceTests,
HelpBrowserTests and ProcessorTutorialTests. AppTests additionally covers F1,
Help buttons, settings drafts, nested node resolution and actual disabled-plugin
package discovery. Native captures can be generated with TERMASTER_HELP_CAPTURE.
Build the complete application before packaging so its QCH, module QCHs and the
selected Qt Help/SQL runtime and SQLite driver are included. Qt notices include
those dependencies under the existing single Qt entry.

## Third-party page and distribution

Add a separate App Help/About action for Third-party components. A versioned
manifest supplies component name, authors, upstream URL, selected version/commit,
license identifier and paths to verbatim license/NOTICE texts. The page presents
credits and links plus readable full original notices; acknowledgements do not
replace license conditions. Package the manifest and texts with each build.
Track only shipped code/assets and the chosen deployment's dependencies, not
unused tests or optional upstream integrations.

Initial repository audit:

| Component | Source evidence | Original notice |
| --- | --- | --- |
| fmt 12.2.1 | components/fmt, commit 208219daff58f2a7438f6931cc2ddc358acf33ef | components/fmt/LICENSE |
| PCRE2 10.49 | components/pcre2, commit 6f9d7c1373262c541324a16a358785b33ef116cf | components/pcre2/LICENCE.md and COPYING |
| SLJIT | components/pcre2/deps/sljit, commit de0259c7aaf36aa40cba8014f3fad3edde9307f9 | components/pcre2/deps/sljit/LICENSE |
| Valijson | components/valijson, commit af2383509277f8e8051acbb3e4b3060f4779aa10 | components/valijson/LICENSE |
| yaml-cpp | components/yaml-cpp, commit 1d8ca1f35eb3a9c9142462b28282a848e5d29a91 | components/yaml-cpp/LICENSE |
| Lucide and Feather-derived icons | components/lucide/SOURCE.md | components/lucide/LICENSE, retain both notices |
| Qt and bundled third-party code | selected Qt kit and deployed modules | deployment-specific Qt license/NOTICE inventory |

The current Qt 6.12.0 MSVC kit includes SPDX/CycloneDX SBOMs under its `sbom/`
directory. Use the actual selected kit/module records to resolve Qt's bundled
compression and other notices; do not infer the deployment from optional upstream
features. The project may use system ZLIB or Qt's bundled ZlibPrivate depending
on the configure result, so the manifest must record that choice.

Project-owned artwork is excluded from the third-party inventory. Third-party
icon notices are retained with the copied upstream assets.

The Third-party components action now provides the offline manifest, credits,
upstream links and full notices. Qt is one component with its bundled notices
available in the license selector. The checked-in bundle is embedded in App and
copied beside the executable; builds do not inspect or lock the installed kit.
Dependency/deployment changes require refreshing the distribution notice inventory.
See [third-party components](third-party-components.md) for maintenance and scope.
This page does not itself fulfill source-availability or other redistribution terms.


FLOW-27 paired families keep help topics associated with the fixed catalog choice.
Parameter reference generation must consume the assembled descriptor for that
choice: unary pages include only common and selected-direction parameters; Codec
pages include common parameters once and both directional groups. The separate
family owners provide the source definitions. HELP-1 generates these references from the assembled descriptors.


## HELP-1 acceptance

Verified with Qt 6.12.0 and MSVC 2022 x64 on Windows:

- Debug and Release application/help/example builds complete. AppTests,
  SettingsSchemaTests, SettingsFormTests, LineflowEditorTests, HelpSourceTests,
  HelpBrowserTests and ProcessorTutorialTests pass. Native drag/optional visual
  fixture checks retain their normal skips; the host disallows the symbolic-link
  fixture. Source containment and malformed-path checks still run.
- Native Windows help tests pass at 100% and 200% scale, including a different
  working directory. Contents, parameter pages and page layout were visually
  inspected. Legacy bitmap font families can produce Qt/DirectWrite fallback
  warnings; the rendered help remains readable. Mixed-monitor transfers were not
  exercised.
- Native search is exercised by typing into Qt's actual query widget and waiting
  for its asynchronous index. Context checks cover dirty settings, nested linked
  nodes, Help buttons, F1 recording in the shortcut editor and zero factory calls.
- Disabled-plugin discovery uses real binary metadata without startup. Original
  QCHs can be deleted while owned snapshots remain readable; unregistering a
  package removes it from navigation/search and retains the displayed page.
  Missing packages/topics and blocked file/network/script resources are tested.
- The developer sample also configures and builds independently against the
  exported SDK, including its QCH. Debug deployment includes Qt Help/SQL and only
  the SQLite SQL driver. After deployment, offscreen tests use the selected kit's
  platform-plugin path explicitly; native deployment remains Windows-oriented.

No real-device or external-network acceptance was used. Runtime-generated private
schema pages are available through context help; they are not added to the
compiled full-text index. Distribution requires the QCH files and the selected
Qt runtime alongside the application and module libraries.


## HELP-3: Reference and isolated examples

The reference groups topics into Getting started, Terminals, Data processing,
Development and Reference. A category can be declared once on manifest content
and overridden per topic. A different category takes precedence over a topic's
parent. Topic selection opens immediately on one click or keyboard selection;
Back/Forward, contextual F1 and Qt Help full-text search remain available.

The nonmodal help window has native minimize/maximize controls and a size grip.
F11 and the visible footer action toggle full screen. Article and example panes
use standard splitters. Ctrl++/Ctrl+- zoom article text; local images fit the
available article width without upscaling. Color accents, section headings,
separators and themed code/table surfaces distinguish the panes.

`HelpCompiler` includes `navigation.json` in each QCH under `/doc/`. This version
1 `termaster.help-navigation` envelope contains bounded topic IDs, titles,
parents, categories, hashed HTML filenames and optional copied preview metadata.
It is generated from the same validated source snapshots as the HTML. Ordinary
external QCH packages can still use the Qt table of contents. No extra runtime
source files or database service are required.

A topic may declare `preview` with a flat Draft 7 `schema`, initial property-keyed
`values`, read-only example `code` and `language` (`python` or `yaml`). The schema
is the content of an ordinary settings-schema envelope. Compiler validation uses
SettingsSchema, including schema bounds, exact numeric validation and reference
restrictions. Preview metadata is limited to 64 KiB, 32 fields and the overall
16 MiB source snapshot; compiled navigation is limited to 4 MiB per package.
The browser revalidates the descriptor before creating any editors.

Examples own a private Settings object, SettingsFormModel and builtins-only
SettingsWidgetRegistry. Values map through each field's x-settings-path; no Apply
or synchronization action is provided. Switching pages destroys the form/model
before their backing settings. Removing a package also clears its preview before
unregistering documentation. No plugin factory is called, Python source is never
executed, no device is opened and no persistent settings file is created. File
chooser controls permit explicit browsing but do not read or create selected
files. Code can be copied into the real editor for an explicit Check/Test.

The Python module owns twelve Codeflow chapters: introduction, first 1x1 node,
paired Rx/Tx, Property metadata, conditional fields, packets/handlers, async
lifecycle, declared child nodes, execution/imports/environments, editor workflow,
recipes and troubleshooting. Eleven complete examples are run in bounded
synthetic subprocess fixtures against the actual SDK. Four preview schemas and
defaults are checked against SDK.describe. The Core catalogue documents all
fifteen builtin widget IDs and domain-specific plugin/application editors,
including consumed options, Python limitations, full YAML descriptors and native
reference pictures. Auxiliary previews remain root presentation rather than
fake persisted properties.


### HELP-3 acceptance

Verified on Windows with Qt 6.12.0 / MSVC 2022 x64:

- All 73 Release CTest suites pass, including PythonHelpExamplesTests, the actual
  Python plugin editor integration, source bounds/atomic replacement, all fifteen
  native previews, context navigation and asynchronous search/snapshot shutdown.
- Eleven complete Python examples compile and execute using synthetic binary,
  NUL/empty, paired, buffering and lifecycle fixtures; child-node examples use
  explicitly simulated child responses rather than claiming real graph acceptance.
- Native Windows captures at 100% and 200% cover the catalogue, hexadecimal/path
  fields, terminal appearance preview and Codeflow Property showcase. One-click
  navigation, responsive images and preview creation also pass at both scales.
- Native App contextual help preserves settings/Lineflow drafts; native window
  minimize/maximize flags, F11 enter/exit and package ownership pass. Existing
  host bitmap-font warnings occur during font enumeration at 200%; controls and
  text remain readable. Mixed-monitor transfers were not exercised.
- Release and Debug application targets build with all compiled help packages.
  Debug runtime tests are intentionally not used for acceptance.

Reference captures are under `docs/images/help-reference/100` and `200`.
Preview source is read-only, not an in-help execution environment. Unsupported
Property/editor options and Embedded limitations are documented rather than
implemented by this documentation task. No real-device/network tests or package
installation were performed.


## HELP-4: Python and YAML code presentation

The help compiler copies fenced code text and language from Qt Markdown block
metadata into each topic's bounded navigation entry. HTML export preserves blank
lines without adding extra line breaks. This keeps the article's code text
identical to the source even after the Qt rich-text export/import round trip.

HelpCodeFormatter applies one presentation-only lexer to article code blocks and
the read-only example pane. Python keywords, definitions/decorators, comments,
quoted/multiline strings and numbers have distinct colors. YAML mapping keys,
quoted strings, literals, numbers, anchors/tags and block scalar text use the same
theme. Highlighting is lexical rather than syntax validation and never imports,
parses as executable Python, loads factories or runs source. Unrecognized fence
languages still use the code font without Python/YAML token coloring.

Both views prefer an installed scalable fixed-pitch font (Cascadia Mono,
Consolas, DejaVu Sans Mono or Menlo), with Qt's system fixed font as fallback.
Inline code uses the same family. Article zoom, text selection, links, clipboard
copying and example source remain intact. The active Qt palette supplies article, tree, example, diagram and token colors.
A live palette change reloads article styles while preserving the selection,
scroll position and interactive example. Generated pages retain code block
metadata within the existing cache budget for recoloring. Article formatting is batched into one document
edit operation; bounded navigation metadata is revalidated on package loading.


### HELP-4 acceptance

Affected Release suites pass: HelpBrowserTests, HelpSourceTests, AppTests,
CodeflowAppTests and PythonHelpExamplesTests. Formatting checks cover every
compiled Python/YAML block in the Core/Python manuals, exact text preservation,
blank lines/indentation, quoted comments, Python triple strings, YAML block
scalars, light/dark token colors, page history and unchanged copied source.

Native Windows checks pass at 100% and 200%, including actual fixed-pitch font
identification and equal ASCII glyph advances. Captures of Python articles and
YAML descriptors with their example panes are under `docs/images/help-syntax`.
The offscreen kit has no installed fonts, so glyph metrics are verified natively
rather than inferred from offscreen font substitutes. Existing bitmap-font
fallback warnings during 200% font enumeration remain unchanged.

Final Release and Debug application builds include the refreshed compiled help.
No Python runtime, plugin execution or persistent settings behavior changed.

## HELP-8 Reference window and processor walkthroughs

The toolbar hosts the Qt Help query widget. Ctrl+K focuses the package search
and submitting a query restores the results pane. Ctrl+F opens a separate
article search. Back and Forward follow article history. The size controls
adjust the article independently of the example editor.

The contents tree and example pane can be hidden independently. The breadcrumb
follows the selected topic's ancestors. Interactive pages place the isolated
settings form above the source. The first tab uses the declared preview code.
A second tab displays the first fenced example in the other supported language
(Python or YAML), when available. Switching tabs updates the copy target and
highlighting without constructing a new draft. Navigating away releases the
draft. Help does not run code.

The [Lineflow walkthrough](../src/Core/Help/Lineflow.md) illustrates placement,
lane direction and recording with editor captures. Some captures predate the
current dialog footer. Follow the article instructions for applying changes.
The [C++ project](../src/Core/Help/NodeSdk.md) includes a standalone packet
test. Its three source blocks were built together against the exported Release
SDK and the binary packet check passed. The [Python guide](../src/PythonProcessor/Help/Authoring.md)
includes handler, coroutine and thread recipes exercised by PythonHelpExamplesTests.
The [window capture](../src/App/Help/Images/HelpWindow.png) shows the native
Windows file path editor with both source tabs.

## HELP-9 Graphical node reference

The compiler links native navigation entries to per-topic JSON resources.
The original HTML remains searchable in Qt Help and readable by external QCH
viewers. HelpBrowser switches the article area to a native Widgets view when
node metadata is present. A painted diagram uses descriptor port names and
shows the opposite Tx direction for paired lanes. Parameter groups retain
schema ordering. The list shows display values and the detail pane shows
stored values, constraints, conditions and a YAML field example when a default
exists. Narrow views stack the panes.

Help borrows the active registry on its owning thread. Catalog entries outside
the compiled reference are resolved on selection and refreshed on registry
changes. These runtime pages are available through Contents and F1, outside
the compiled full-text index. Composite properties use the bounded occurrence
expansion. Inline F1 snapshots use checked metadata and the bounded generated
page cache. Neither path constructs a processor or executes user source.
Descriptions are shown when supplied by the descriptor.

## Node documentation verification

The [SDK contract](node-documentation.md) defines one article format.
HelpCompiler places the node record beside the static HTML in the QCH.
Only the relative resource name enters navigation. The live reader composes
Markdown, the port diagram, field notes, YAML and related links. The
[Base64 Codec capture](../src/Core/Help/Images/NodeDocumentation.png)
shows the default placement and the selected Line length field.

### Coverage

- [Catalog fixture](../tools/tests/Processing/ProcessorCatalogBaseline.json)
  covers 28 native entries and both inline Python templates. Comparison with
  the pre-change catalog found only documentation metadata, schema hints and
  the two template source changes. The [independent baseline](../tools/tests/Help/NodeBaseline.json)
  checks port labels, paths, types and declared defaults for 120 native fields
  against the actual QCH. Every native page has a summary, example and
  descriptions for its configurable fields.
- [Shared record](../tools/tests/Help/NodeGolden.json) checks C++ and Python
  normalization. Additional fixtures cover missing bodies, stripped
  docstrings, duplicate markers, code fences, unsafe paths, images, stale
  keys, generated sections and captured text after removing its source.
  Python validates layout during Check. Both runtime modes use the checked
  documentation when comparing execution descriptors.
- The packaged Python plugin ran in a temporary application fixture with
  isolated data. CodeflowAppTests exercises publication, F1, separate process
  and embedded execution, cancellation, provider unload and reload. The
  Help tests open copied QCH packages, exercise local find, history and
  package search, and enumerate the compiled native pages.
- Windows Release passed all 92 configured CTest entries. Debug passed
  HelpBrowserTests, CodeflowAppTests, LineflowPluginTests and LineflowSdkTests.
  The external SDK consumer built in a temporary source tree. Editing only
  Prefix.md refreshed the deployed article. All six Qt Test results passed.
  The extracted C++ tutorial built and passed NodeTests. NativePacketVectors
  passed in a separate exported-SDK build. PythonHelpExamplesTests executes
  the guide examples and compares the embedded previews.
- Native Windows captures were inspected at 100% in a wide light window
  and 200% in a narrow dark window. Use `TERMASTER_HELP_CAPTURE` with the
  `captureReferencePages` test and optionally set `TERMASTER_HELP_NARROW`
  and `TERMASTER_HELP_DARK`. The desktop constrained the external window
  height at 200%. These are sample visual checks. Packet suites use
  synthetic input. Prose examples are not all executable test vectors.
  No installed user application or workspace was replaced.

## HELP-10 Reference checks

[PythonHelpExamplesTests](../tools/tests/Python/HelpExamplesTests.py) compares
the published Property, Input and Output signatures with the SDK. It checks
topic references against the shipped manifests and native catalog fixture,
detects headings joined to prose and checks widget coverage for settings
descriptors. Optional tutorial guides are reached through the installed
plugin. The standard reference must remain usable without those packages.

[PacketRunner](../src/PythonProcessor/Runtime/termaster/PacketRunner.py)
passes the resolved entry path and the source text to its isolated helper.
Relative imports use the entry module directory. Markdown is resolved there
and image paths are relative to the article. The
[regression test](../tools/tests/Python/DocumentationTests.py) loads a
temporary module with a sibling import and an article in a subdirectory.

The Windows Release check covered 77 topics across five QCH packages.
All 264 local links and resource references resolved. The
[integer tag editor](../src/Core/Help/WidgetIntegerTags.md) was inspected
in the native Help window. A separate packaged-runner check processed
binary and empty packets after removing the article from the fixture.
No external endpoint or serial hardware was used for these checks.

## HELP-11 Article presentation

The Python Codeflow overview demonstrates packet handling with a prefix
example. The editor and boundary guides own their screenshots. Shipped
articles reject Mermaid source fences in the help example tests. Standalone
images use single line spacing so text leading cannot scale with image height.

Release checks covered 77 pages, 262 local references and 11 distinct image
sources across five packages. The Codeflow and Lineflow windows were inspected
on Windows. All five affected Help and Codeflow test suites passed.
