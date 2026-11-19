# Terminal windows and input

A group owns tabs, local toolbar and status controls. Commands target the focused group in their window. Drag a tab onto another strip to join it, onto an edge to split, or outside to create a secondary window. Whole-group dragging retains its tabs and controls. Closing a secondary window returns its terminals to the main window.

Interactive input sends keyboard bytes. **Buffered input** retains a draft until submission; Shift+Enter inserts a newline. The configured terminator is appended. Display wrapping never changes transmitted bytes.

**Local echo** displays user input locally, separately from received data and terminal-generated replies. Use it when the device does not echo input; otherwise characters may appear twice.

File and periodic sending share the bounded pipeline. Acceptance into a queue is not proof of delivery. Stop sending cancels owned producers.

[Shortcuts](help:shortcuts) · [Processing](help:processing)


## Cursor, selection and screen state

Text and screen settings include **Cursor shape**: Automatic (terminal), Block
outline, Underline and Vertical bar. Automatic follows terminal cursor-style
sequences; fixed shapes affect only rendering and preserve requested blinking.
Changing only the cursor shape keeps selection, screen contents and geometry.

Double-click a word to select it. Double-click inside that selected word again
to select its whole logical line, joining soft-wrapped parts. A normal selection,
a different word, screen/history resets or a geometry change starts a fresh gesture.
Mouse reporting still takes precedence; hold Shift to select locally.

Each terminal group shows the active terminal's one-based cursor line/column and
screen columns × rows. ALT indicates the alternate screen. Hover the indicator
for history count and full screen details. Updates are coalesced and follow tab
moves and detached groups without changing terminal ownership or transport.
