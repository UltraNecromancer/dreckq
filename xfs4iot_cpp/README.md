# XFS4IoT — native C++ port (Lab B, Python-free)

The modern XFS generation (WebSocket + JSON) reimplemented in C++, replacing the Python
`xfs4iot/` server + client. Everything from scratch: the WebSocket layer, the JSON message
layer, and the services.

## What's here

| File | What it is |
|------|-----------|
| `src/ws.cpp` | WebSocket (RFC 6455): the HTTP upgrade handshake (**SHA-1 + base64**, both hand-written) and the **frame codec** (FIN/opcode, client masking, 7/16/64-bit lengths) |
| `src/xfs4iot.cpp` | the XFS4IoT **message layer** (Command / Acknowledge / Event / Completion) + a tiny JSON extractor |
| `src/server.cpp` | ServicePublisher (discovery) + a virtual CashDispenser service |
| `src/client.cpp` | discovers the dispenser, then runs a withdrawal |

## Run

```bash
./build/xfs4iot_server           # terminal 1
./build/xfs4iot_client 80        # terminal 2  (dispense $80)
```

Verified flow (all native C++):

```
--> COMMAND     ServicePublisher.GetServices
<-- COMPLETION  ... serviceUri ws://127.0.0.1:8082/.../CashDispenser
--> COMMAND     CashDispenser.Dispense  {"amount":80}
<-- ACK
<-- EVENT       NotesDispensed {"denomination":50,"count":1}
<-- EVENT       NotesDispensed {"denomination":20,"count":1}
<-- EVENT       NotesDispensed {"denomination":10,"count":1}
<-- COMPLETION  code=success {"breakdown":{"50":1,"20":1,"10":1}}
```

## Same model as the Python lab, now in C++

The `Command → Acknowledge → Event* → Completion` sequence, the ServicePublisher discovery
step, and the per-service WebSocket endpoints are identical to the Python `xfs4iot/` lab —
this is a faithful port, not a redesign. It's built on the same cross-platform `net.cpp`
(Winsock/POSIX) as the rest, so it builds on Windows too via the top-level CMake.

## Honest scope

- **Real:** a working RFC 6455 handshake (correct `Sec-WebSocket-Accept` via SHA-1+base64)
  and frame codec (masking, extended lengths), plus the XFS4IoT message envelope.
- **Simplified:** the JSON parser is a minimal key-extractor (fine for these controlled
  messages, not a general JSON library); only the CashDispenser + ServicePublisher services
  are ported (CardReader/PinPad would follow the same pattern); one connection at a time.
  A production stack uses a vetted WebSocket + JSON library and the full XFS4IoT schema.

## The Python lab is now superseded

`xfs4iot_cpp/` replaces the Python `xfs4iot/` (server.py/client.py/protocol.py). The Python
version can be kept as a reference or removed — the whole lab now builds and runs as native
DLLs + EXEs with no Python required.
