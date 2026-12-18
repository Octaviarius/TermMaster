# Lineflow editor

Build a processing diagram, configure each operation and attach it to a terminal. The processor catalog is on the left, the sequence is in the center and the selected occurrence's properties are on the right.

![Lineflow editor with processor catalog, sequence and operation properties](Images/LineflowEditor.png)

## Choose where to save the diagram

| Choice | Use it for | Where changes belong |
| --- | --- | --- |
| Workspace block | A reusable processing sequence shared by terminals | Separate workspace processor YAML files |
| Inplace | A diagram used by one terminal | That terminal's session configuration |
| Terminal property overrides | Different parameters for one use of a saved block | The selected terminal |

A terminal selects Bypass or one paired Lineflow. Bypass retains the diagram and selection without running them. Only 2 × 2 diagrams can be selected at the terminal root; reusable 1 × 1 blocks remain available inside either lane.

## Create a reusable block

1. Open Workspace settings and select **Processing** to reach the processor catalog and editor.
2. Choose **Create block** in the Lineflow toolbar and enter a descriptive name.
3. Choose **1 × 1** for a single sequence or **2 × 2** for paired Rx/Tx processing.
4. Set a group to keep related blocks together in the catalog.
5. Add operations and configure them before choosing **Apply**.

Blocks have unique catalog IDs and mutable names/groups. Nodes have unique names within a block. Automatic names use the first free positive number, starting with **Gate 1**, then **Gate 2** for a second Gate. A freed number can be reused. Renaming a block does not create another block.

## Place and configure an operation

1. Search the left palette for a processor or reusable block.
2. Drag it into the desired insertion position, or select it and use **Insert selected processor**.
3. Select the inserted operation. Change its occurrence name and parameters in **Operation properties**.
4. Drag operations to reorder them, or use **Move operation up** and **Move operation down**.
5. Select an unwanted operation and choose **Remove selected operation**.

Port labels identify inputs/outputs. Read them before connecting a codec to a framer: an encoder produces encoded bytes, while a decoder expects them. Select a node and press F1 or Help for its compiled reference. Missing plugin documentation falls back to its metadata/schema without instantiation.

## Arrange nodes and lanes

In a paired diagram, Rx carries device data toward the terminal. Tx carries terminal output toward the device. Follow the arrows: the two lanes run in opposite directions. A unary node occupies one lane; a duplex node spans both. An unused lane passes packets unchanged. Catalogs filter by topology.

![Paired diagram with separate Rx and Tx paths](Images/LineflowPaired.png)

Place a one-input/one-output processor on the required lane. Use a duplex codec when its receive and transmit halves must share one configuration. For example, HEX Codec normally decodes incoming HEX on Rx and encodes outgoing bytes on Tx.

## Flip a duplex operation

1. Select the duplex operation in the center sequence.
2. Choose **Flip selected duplex operation**, or its flip control on the card.
3. Check the displayed port labels and arrows again.

Reversing a duplex node rotates the port mapping by 180 degrees. Flipping changes which half handles each lane; it does not change the processor's settings. Unary operations cannot be flipped.

![Flipped duplex operation and its port mapping](Images/LineflowFlipped.png)

## Name and reuse blocks

1. Create and apply a small 1 × 1 block for a repeated task, such as framing followed by decoding.
2. Select another block and insert the saved block from the workspace catalog.
3. Double-click a composition, or press its compact editor button, to open its editor.
4. Edit the definition to change the reusable block, or use terminal occurrence properties for a terminal-specific adjustment.

Reusable blocks may include other blocks with bounded depth and cycle validation. Repeated occurrences keep independent settings and runtime state. A linked view shows the referenced definition; open that definition to edit its structure. Removing a block definition leaves its references visible for repair.

## Apply changes

Apply commits drafts. Correct the reported validation or save error before retrying. Closing the editor discards changes made since the last successful Apply.

Reusable blocks are separate workspace YAML files. A terminal-local Inplace definition stays in that terminal session configuration as one paired diagram. Editing a processor form or opening an editor does not start a connection.

## Select terminal processing

1. Select the terminal to configure and open its **Processing** controls, or **Terminal settings → Processing → Lineflow**.
2. Choose **Lineflow** and select a saved paired block, or select **Inplace** and open its editor.
3. For Inplace, arrange both lanes in the terminal-local 2 × 2 diagram.
4. Use **Use changes** to transfer editor changes into the terminal settings draft when editing through settings.
5. Apply the containing window or terminal properties to save the draft.

Use Bypass to suspend processing while retaining the selected diagram. An active graph change replaces the old graph; buffered framing state is not carried into the replacement.

## Test a diagram with known packets

1. Begin with a small, known input and write down the expected bytes after each operation.
2. Verify Rx and Tx separately. Include an empty packet and binary data when the protocol permits them.
3. For a stream framer, split a delimiter or length-prefixed message between inputs, then supply several messages together.
4. Check the port direction, codec settings and framing boundaries if the result differs.
5. Enable boundary recording when exact received and transmitted bytes are needed for comparison.

Transport reads are chunks, not messages. Executors preserve packet boundaries. A processor may produce zero or several packets; use a configured Framer to establish messages. Queue acceptance does not prove delivery to a device. These checks require a controlled input source; the editor does not send test commands automatically.

## Example: decode a line of HEX

1. Create a paired block called **HEX lines**.
2. Place **Delimiter Framer** on Rx and configure its ending for the peer's line terminator.
3. Place **HEX Decoder** after the framer in the Rx arrow direction. Enable whitespace handling when terminators or spaces remain in each frame.
4. Leave Tx empty to send terminal bytes unchanged, or add **HEX Encoder** on Tx if the peer expects encoded output.
5. Apply and select the block on the terminal.

For incoming `41 42` followed by a newline, the decoder should produce the bytes `AB` once the framer emits the completed line. An incomplete line remains buffered according to the framer's limits.

## Configure recording and copy branches

Select Initial/Device or Final/Terminal boundary controls to choose recording settings without adding palette entries. Device recording helps inspect wire-side bytes; Terminal recording helps inspect processed data.

![Device boundary packet recording settings](Images/LineflowRecording.png)

[Boundary recording](help:processing.boundaries) distinguishes raw bytes from rendered terminal lines. [Tap](help:processing.tap) processes copies in a private single-line branch while forwarding original packets unchanged. Use a Tap when a transformed copy should be recorded without changing the main stream.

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

## Related topics

- [Packet processing](help:processing)
- [Framing](help:processing.framing)
- [Codecs and envelopes](help:processing.codecs)
- [Boundary recording](help:processing.boundaries)
- [Tap](help:processing.tap)
- [Parameter reference](help:processing.nodes)
