# Lineflow editor

Choose a processor from the left palette, place it in the center sequence and configure its occurrence on the right.

## Arrange nodes and lanes

Drag operations to reorder. A unary node occupies one lane; a duplex node spans both. Port labels identify inputs/outputs. Reversing a duplex node rotates the port mapping by 180 degrees.

## Name and reuse blocks

Blocks have unique catalog IDs and mutable names/groups. Nodes have unique names within a block. The first occurrence uses its plain name; later occurrences receive a spaced numeric suffix. Reusable blocks may include other blocks with bounded depth and cycle validation.

## Apply changes

Apply commits drafts. Reusable blocks are separate workspace YAML files. A terminal-local Inplace definition stays in that terminal session configuration as one paired diagram.

## Select terminal processing

Terminals select Bypass or one paired Lineflow. An unused lane passes packets unchanged. Reusable one-line blocks remain available inside either lane. Catalogs filter by topology. Select a node and press F1 or Help for its compiled reference. Missing plugin documentation falls back to its metadata/schema without instantiation.

## Configure recording and copy branches

Initial/Device and Final/Terminal boundary controls select recording settings without adding palette entries. [Boundary recording](help:processing.boundaries) distinguishes raw bytes from rendered terminal lines.

Double-click a composition, or press its compact editor button, to open its editor. [Tap](help:processing.tap) processes copies in a private single-line branch while forwarding original packets unchanged.

## Edit terminal properties

The terminal processing properties show nested composition occurrences as a
flat table with collapsible section headers. Each occurrence owns its groups and declared fields, including
boundary recording settings. Repeated blocks retain independent terminal
settings. Expand or collapse sections without losing drafts or reset state.
Per-field Reset restores the inherited value in the draft; Apply commits changes
and Revert discards unapplied edits.

Section headers span the full table width; rows stay aligned without tree indentation.
Nested headers show slash-separated paths. Click a header once to toggle its fields,
or use Collapse all / Expand all.

Slash-separated group labels and field titles form presentation sections beneath
the occurrence. Python Property groups and native C++ settings-schema `x-group`
annotations share this layout. Grouping does not change configuration keys,
settings paths or occurrence addresses. Complex object/array values keep their
YAML or custom editor.

Inline source parameter controls use the last Check/Apply metadata, or initial
template metadata. Opening properties does not execute source. **Edit source…**
remains available for nodes with no declared parameters.
