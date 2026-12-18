# Settings widget catalogue

Widget names are case-sensitive. Builtins are available from Core; plugin editors require their owning plugin and a registered factory. Choose the editor through `x-widget`, never through a field name convention. The live examples use the same native settings editors as application forms and keep changes in an isolated draft.

| Widget | Purpose | Schema type |
|---|---|---|
| [`boolCheckBox`](help:widget.boolCheckBox) | Boolean checkbox | boolean |
| [`stringLineEdit`](help:widget.stringLineEdit) | Single-line text | string |
| [`password`](help:widget.password) | Password text | string |
| [`multiline`](help:widget.multiline) | Multiline text | string |
| [`integerTags`](help:widget.integerTags) | Removable integer list | array of integers |
| [`integer`](help:widget.integer) | Decimal integer | integer |
| [`hexInteger`](help:widget.hexInteger) | Hexadecimal integer | integer |
| [`number`](help:widget.number) | Real number | number |
| [`enumCombo`](help:widget.enumCombo) | Enumerated choice | scalar with enum |
| [`fontFamily`](help:widget.fontFamily) | Font family | string |
| [`color`](help:widget.color) | Color picker | string |
| [`filePath`](help:widget.filePath) | File path | string |
| [`directoryPath`](help:widget.directoryPath) | Directory path | string |
| [`yaml`](help:widget.yaml) | Structured YAML | object, array or scalar |
| [`terminalPreview`](help:widget.terminalPreview) | Terminal appearance preview | root auxiliary |
| [`timestampPreview`](help:widget.timestampPreview) | Timestamp output preview | root auxiliary |

## Where the examples belong

For a Lineflow node, declare fields on the class. In [C++](help:developer.nodesdk)
use `node.property("limit", &Example::_limit).defaultValue(10).widget("integer")`
inside `describe`. In [Python](help:processing.codeflow.properties) use
`limit = Property(int, default=10, widget="integer")` in the class body.
The SDK generates the form. There is no separate node descriptor to save.

The **YAML** tab shows the settings schema used by the preview. Native UI
developers can use this format in a plugin settings resource. Some editors,
including integer tags and auxiliary previews, are specific to native forms.

## Choosing a default

Without an explicit hint an enum uses a combo, boolean a checkbox, integer/number a spinbox and string a line edit. Objects, arrays, untyped values and null use YAML. This is a flat form: nested objects do not create nested panels. An unknown explicit widget name fails creation rather than silently falling back.

`x-settings-path` is relative to the settings node/overlay and defaults to the field key. Bindings must be unique and cannot overlap as parent and child. `title` labels the field, `description` supplies help, `x-group`/`x-order` control placement, and root `x-groups` declares group layout. Defaults seed drafts; Apply is the explicit persistence boundary. Read-only, inheritance, presence and reset are form concerns shared across editors.

## Options and Python declarations

Only options documented on each page are consumed. Common bound-field `fullWidth` removes the separate label and spans the row. `suffix`, `prefix`, `decimals`, `compact`, `labels`, `singleStep` and `placeholder` on ordinary text editors are not implemented builtin controls. JSON Schema validation keywords belong on the field, not inside `x-widget-options`.

Python `Property` supports bool, int, float, str, pathlib.Path and scalar Enum. Extra keyword arguments become `x-widget-options`; `widget_options={...}` would create a nested unused option. Python `title` is the field title, so a chooser's options.title requires YAML. Python `step` generates `multipleOf` validation, not a stepping UI option. Path kind="directory" selects directoryPath. dict/list are not supported Property types; use a YAML descriptor for complex values. Root auxiliary previews cannot be expressed as a Property.

## Native examples

These bundled native application reference captures show real controls; they are illustrative captures, while the live examples use the current local Qt style and installed fonts.

![Native font, color and terminal appearance editors](Images/WidgetAppearance.png)

![Native shared file and directory path editors](Images/WidgetPaths.png)

## Validation and limits

YAML parsing is bounded to 4 MiB, depth 64 and 100000 nodes. Aliases, duplicate keys, external references, reference cycles and non-finite numbers are rejected. Integer schema constants and values must be within ±9007199254740991. An editor hint changes presentation, not validation. The isolated help samples contain no device operations, persistence actions or arbitrary code execution.

## Related topics

- [Plugin-owned editors](help:developer.widgets.plugins) for availability and domain-specific selectors.
