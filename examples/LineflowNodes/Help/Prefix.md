## Usage

Prepend the configured UTF-8 prefix to each packet. Payload bytes, including NUL, remain intact.

## Example

With the default prefix `RX: `, input `41 00` produces `52 58 3A 20 41 00`.

## Limits

The prefix contains at most 256 UTF-16 code units. The resulting packet must fit the configured runtime byte limit. An empty prefix passes the packet unchanged.
