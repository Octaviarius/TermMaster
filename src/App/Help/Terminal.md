# Terminal windows and input

Arrange terminal views and choose how to send keyboard, pasted or buffered input.

## Arrange tabs and groups

A group owns tabs, local toolbar and status controls. Commands target the focused group in their window. Drag a tab onto another strip to join it, onto an edge to split, or outside to create a secondary window. Whole-group dragging retains its tabs and controls. Closing a secondary window returns its terminals to the main window.

## Send keyboard and buffered input

Interactive input sends keyboard bytes. **Alt+V** pastes directly without opening the draft or adding a command terminator. **Buffered input** retains a draft until submission; Shift+Enter inserts a newline. The configured terminator is appended. Display wrapping never changes transmitted bytes.

## Display local echo

**Local echo** displays user input locally, separately from received data and terminal-generated replies. Use it when the device does not echo input; otherwise characters may appear twice.

## Send files and periodic data

File and periodic sending share the bounded pipeline. Acceptance into a queue is not proof of delivery. Stop sending cancels owned producers.

## Cursor, selection and screen state

**Terminal → Screen** offers four cursor shapes. Choose Automatic (terminal), Block
outline, Underline and Vertical bar. Automatic follows terminal cursor-style
sequences; fixed shapes affect only rendering and preserve requested blinking.
Changing only the cursor shape keeps selection, screen contents and geometry.

Double-click to select a word. Click a third time in the same cell within the
double-click interval to select the whole logical line, including soft wraps.
Mouse reporting still takes precedence; hold Shift to select locally.

Each terminal group shows the active terminal's one-based cursor line/column and
screen columns × rows. ALT indicates the alternate screen. Hover the indicator
for history count and full screen details. Updates are coalesced and follow tab
moves and detached groups without changing terminal ownership or transport.

## Related topics

- [Shortcuts](help:shortcuts)
- [Processing](help:processing)
