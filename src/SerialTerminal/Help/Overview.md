# Serial ports

Configure a serial terminal to match its peer before connecting.

## Configure the port

1. Open **Terminal / Settings** and select **Connections / Serial Port**.
2. Select the device and match the baud rate, data bits, parity, stop bits and flow control to the peer.
3. Check DTR and RTS against the device requirements. Both default to off.
4. Apply the settings and choose **Connect** when ready.

## Open and restore connections

New terminals start disconnected. Reopening a session can reopen a port that was requested before the session closed. Stop the connection before closing the session if it should stay disconnected.

## Manage baud rate suggestions

Open **File / Workspace settings**, then **Connections / Serial Port**. Enter a speed and choose **Add**. Use the cross on a tag to remove a suggestion. The workspace accepts up to 256 unique positive rates. A terminal can also use a rate outside the list if the device and driver support it.

## Handle device loss

Unplugging a device retains the connection request. Check the port identifier when reconnecting the device. Stop the connection to cancel the request. If the port opens but text is garbled, verify the speed and frame settings before changing the display.

## Related topics

- [Terminal input](help:terminal)
- [Settings](help:settings)
- [Integer tags](help:widget.integerTags)
