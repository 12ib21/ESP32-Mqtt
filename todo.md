# TODO: QoS publish (Option B — manual implementation)

## Context

PubSubClient 2.8.0 does not expose a `qos` parameter on any `publish()` overload.
All outgoing publishes are hardcoded to QoS 0 (at most once). The wrapper
therefore cannot offer QoS 1 or QoS 2 publish without bypassing PubSubClient's
`publish()` and constructing MQTT PUBLISH packets manually.

This file documents the design for Option B, to be implemented later if QoS
publish is required.

## What Option B entails

### Packet construction
Build a PUBLISH fixed header manually:
- Byte 0: `0x30 | (qos << 1) | (retain ? 1 : 0)`
  - QoS 0: `0x30`
  - QoS 1: `0x32` (DUP flag bit set on retransmit)
  - QoS 2: `0x34`
- Remaining length (variable-length integer encoding)
- Topic name (2-byte length + UTF-8 bytes)
- Packet Identifier (2 bytes, required for QoS 1 and 2)
- Payload bytes

### QoS 1 — at least once
- Store the outgoing message (topic, payload, packet ID, timestamp, retry count)
- Wait for `PUBACK` from broker
- On timeout, retransmit with `DUP` flag set
- Remove from store on `PUBACK`

### QoS 2 — exactly once
- Four-step handshake: `PUBLISH` → `PUBREC` → `PUBREL` → `PUBCOMP`
- Store state per message ID through each step
- Handle `PUBREC` by sending `PUBREL`
- Handle `PUBCOMP` by clearing the stored message
- Retransmit `PUBLISH` (with DUP) if no `PUBREC`; retransmit `PUBREL` if no `PUBCOMP`

### Required state machine
- Map of packet ID → {topic, payload, qos, state, retry_at, retry_count}
- States: `PENDING_PUBACK`, `PENDING_PUBREC`, `PENDING_PUBCOMP`
- Packet ID allocator (wrap at 65535, never reuse an in-flight ID)
- Retransmission timer (configurable, default ~20 s per MQTT spec)

### Integration points in wrapper
- `loopTask()` must drive the QoS state machine (check timeouts, retransmit)
- `reconnect()` / connection loss must decide what happens to in-flight QoS 1/2 messages
- `publish(topic, payload, qos, retain)` and `publish(topic, payload, length, qos, retain)` overloads
- `subscribe(topic, qos)` — PubSubClient already supports this; expose it
- Last Will QoS — already supported via `setWill()` qos param

### Estimated effort
Medium–high (~300–500 lines of protocol state machine + tests). This duplicates
reliability logic that PubSubClient already provides for QoS 0 only.

## Alternative (not implemented)
Switch to a different MQTT client library that exposes QoS on publish, then
rework the wrapper around it.

## Decision log
- v1.3.0: Documented QoS 0 limitation in README; deferred Option B to this todo.md.
- v1.4.1 (unreleased): Hardened the reconnect loop
  - Read _connectionStateCallback under the mutex in loopTask() (data-race fix)
  - Capped stopLoopTask() task-exit wait at 5 s (no indefinite block)
  - Only (re)subscribe while connected in restoreSubscriptionsLocked()
  - Added disconnect(): graceful DISCONNECT, no Last Will, suppresses auto-reconnect
  - Added isSubscribed(topic): best-available local subscription state
  - Documented SUBACK limitation: PubSubClient 2.8.0 does not expose SUBACK,
    so broker acceptance of a subscribe cannot be confirmed at the protocol level.
- v1.5.0 (released): disconnect() and isSubscribed() API; reconnect-loop hardening.