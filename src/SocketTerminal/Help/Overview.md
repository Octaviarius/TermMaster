# Socket connections

Termaster connects to a remote TCP or UDP endpoint as a client. Listening servers, TLS and Telnet negotiation are unavailable.

## Configure the endpoint

1. Open **Terminal / Settings** and select **Connections / Socket**.
2. Choose TCP or UDP. Enter the remote host name or IP address and the remote port.
3. For automatic local binding, leave the local address empty and set the local port to 0. To use a particular interface, enter its numeric local address.
4. Apply the settings and choose **Connect**.

The connection timeout covers setup. Keep alive and No delay apply only to TCP.

## Understand received data

| Protocol | What Open means | What arrives |
| --- | --- | --- |
| TCP | The connection handshake succeeded. | A byte stream. One read may contain part of a message or several messages. |
| UDP | The local socket is ready for the selected peer. The peer may be offline. | Each received datagram produces one callback, including an empty datagram. |

The terminal displays bytes continuously. For TCP protocols with a delimiter, use a [Framer](help:processing.framing) to assemble messages before decoding. UDP preserves datagram boundaries at the socket but does not guarantee delivery or ordering. Each UDP write sends one datagram. Writes above 65507 bytes are rejected.

## Send an HTTP request

For a plain HTTP/1.1 server over TCP, include the request line, a Host header and a final empty line. Use CRLF line endings. A server may wait for the blank line before replying. An HTTPS endpoint requires TLS.

## Related topics

- [Terminal input](help:terminal)
- [Settings](help:settings)
