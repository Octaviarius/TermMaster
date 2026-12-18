# Processor parameter reference

Select a processor in **Contents** or press **F1** on a Lineflow operation. Built-in nodes are available offline. Registered plugin and workspace nodes appear while their catalog is active.

## Read generated pages

Read the port names in the direction of the arrows. In a duplex block, received data travels down the left lane (Rx) and outgoing data travels up the right lane (Tx).

Select a parameter on the left to see its key, type, default, limits and YAML example on the right. **Ctrl+F** also finds a parameter by its stored key. Narrow windows put the details below the list.

For example, open [Base64 Codec](help:processor.native.base64-codec) and select **Encode / Line length**. The default of 0 keeps output on one line. A value of 76 wraps the output every 76 characters. The **Decode** settings apply independently.

![Base64 Codec with Line length selected](Images/NodeDocumentation.png)

## Combine an article with live settings

Use **Usage** to choose a node and **Example** to compare input and output
bytes. Select a field to read its notes. For a composite, check the instance
name above the field. Two copies of a child can use different values.

**Search** indexes packaged articles. For a plugin or workspace node, use
**Contents** or **F1**, then **Ctrl+F** within the page. A separate guide is
linked from the reference when available. Opening Help reads the published
description without running the processor.

## Read string defaults

String defaults are shown as JSON literals. Quotes and escaped characters describe the stored value; they are not necessarily text to paste verbatim into a control.

## Related topics

- [Framing](help:processing.framing)
- [Codecs](help:processing.codecs)
- [Timestamp](help:processing.timestamp)
