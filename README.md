# ESP32-Mqtt

A small MQTT client wrapper for ESP32 Arduino projects. It uses
[PubSubClient](https://github.com/knolleary/pubsubclient) for MQTT communication
and starts a FreeRTOS task to keep the client loop running and reconnect when
Wi-Fi is available.

## Requirements

- An ESP32 board using the Arduino framework
- The PubSubClient library
- A Wi-Fi network with internet access for the public-broker examples

## Examples

The [`Publish`](examples/Publish/Publish.ino) and
[`Subscribe`](examples/Subscribe/Subscribe.ino) sketches show how to send and
receive messages. Set `WIFI_SSID` and `WIFI_PASSWORD` in the sketch before
uploading. Both examples use the same demo topic; choose a unique topic and
set it in both sketches to see published messages arrive without colliding
with other users.

They connect to the [public Eclipse Mosquitto test broker](https://test.mosquitto.org/)
at `test.mosquitto.org:1883`. No account or broker configuration is needed.
The examples start the MQTT loop task with `mqtt.begin()` and do not need to
call `mqtt.loop()` from Arduino's `loop()`.

The [`Password`](examples/Password/Password.ino) example demonstrates broker
username/password authentication. Replace its broker address and credential
placeholders with values from a broker that requires authentication; it will
not work with the unauthenticated public test broker.

The [`LWT`](examples/LWT/LWT.ino) example demonstrates a Last Will and
Testament: it calls `setWill()` before `begin()` so the broker publishes an
"offline" notice if the device disconnects ungracefully, and shows the
optional `clearWill()` call to withdraw the will.

The [`Binary`](examples/Binary/Binary.ino) example demonstrates publishing
raw binary payloads with `publish(topic, payload, length, retain)`, sending a
packed sensor reading as bytes instead of a text string.

The [`Complete`](examples/Complete/Complete.ino) example combines the core
features in one sketch: client ID, clean session, reconnect interval, Last
Will, connection-state callback, message callback, retained publish, and QoS
1 subscribe — with state/isConnecting diagnostics.

The [`Advanced`](examples/Advanced/Advanced.ino) example demonstrates the
tuning APIs: task stack size, buffer size, keep-alive, socket timeout, clean
session, binary publish, state() monitoring, and the stopLoopTask()/begin()
lifecycle.

### Public broker security

The public broker is shared, unauthenticated, and uses unencrypted MQTT on port
1883. Other users may see messages or publish to the same topics, and the
service may be unavailable or change without notice. Do not send passwords,
personal information, or other sensitive data, and choose a unique topic for
your tests.

For real projects, use a private broker (self-hosted or managed) with
authentication, topic access controls, and network restrictions. This wrapper
currently uses plain `WiFiClient` and does not provide TLS; use a TLS-capable
client/transport if encrypted connections are required. Simply self-hosting a
broker does not automatically make a connection secure. The password example
uses plaintext TCP, so do not use real credentials over an untrusted network.
Keep real Wi-Fi and MQTT credentials out of source control.

## Quick start

Connect the ESP32 to Wi-Fi before starting the MQTT client:

```cpp
#include <WiFi.h>
#include <ESP32-Mqtt.h>

Mqtt mqtt("test.mosquitto.org", 1883);

void setup() {
  Serial.begin(115200);
  WiFi.begin("YOUR_WIFI_NAME", "YOUR_WIFI_PASSWORD");
  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
  }

  if (!mqtt.begin()) {
    Serial.println("Failed to start MQTT loop task");
  }
}
```

For a broker requiring username and password, provide both credentials:

```cpp
Mqtt mqtt("your-broker.local", 1883, "username", "password");
```

## Client ID

Set a client ID before calling `begin()` if the broker requires a particular
ID:

```cpp
mqtt.setClientId("esp32-meter");
if (!mqtt.begin()) Serial.println("Failed to start MQTT loop task");
```

If no ID is set, the Wi-Fi MAC address is used when connecting.

## API

- `begin()` configures the broker and starts the background loop task. It
  returns `false` if the task could not be started.
- `startLoopTask()` starts the background task if it is not already running
  and returns `true` if it is running or was started successfully.
- `stopLoopTask()` stops the background task.
- `reconnect()` attempts a connection when Wi-Fi is connected and restores
  remembered subscriptions.
- `setCallback(callback)` registers a PubSubClient-compatible message callback.
- `connected()` reports whether the MQTT broker connection is active.
- `publish(topic, payload)` publishes a text payload and reports whether the
  packet was sent. The retain flag defaults to `false`.
- `publish(topic, payload, retain)` publishes a text payload with an explicit
  retain flag. When `retain` is `true`, the broker keeps the last message on
  the topic and delivers it to new subscribers.
- `publish(topic, payload, length, retain)` publishes a raw binary payload of
  `length` bytes. The payload is not required to be null-terminated, so this
  works for structs, sensor readings, or any binary data. The retain flag
  defaults to `false`.

### Publish QoS limitation

All `publish()` overloads send at **QoS 0 (at most once)**. PubSubClient 2.8.0
does not expose a `qos` parameter on its `publish()` methods, so the wrapper
inherits this limitation. Messages are sent once and not retransmitted if the
broker is unreachable; if guaranteed delivery is required, use QoS on the
subscriber side or switch to an MQTT client that exposes QoS on publish.

QoS is available in other parts of the API:
- `setWill(topic, payload, retain, qos)` accepts a QoS for the Last Will
- `subscribe(topic, qos)` accepts a QoS for subscriptions (see below)
- Incoming publishes at QoS 1 and 2 are received by your callback normally

### MQTT QoS levels

MQTT defines three Quality of Service levels for message delivery:

| QoS | Guarantee | Duplicates possible? | Best for |
|-----|-----------|---------------------|----------|
| **0** — At most once | Sent once, no retry | No | High-frequency telemetry where occasional loss is acceptable (sensor readings, status updates) |
| **1** — At least once | Retried until acknowledged | Yes | Control messages where delivery matters more than exact-once; receiver must handle duplicates idempotently |
| **2** — Exactly once | Four-step handshake ensures delivery once | No | Critical commands where acting twice is harmful (actuate a relay, trigger an alarm) |

Higher QoS levels cost more bandwidth, latency, and RAM due to acknowledgment
handshakes and message-state tracking.

- `subscribe(topic, qos)` subscribes with the given QoS level. The default is
  QoS 0. When the connection drops and reconnects, remembered subscriptions are
  restored at their original QoS. Call `subscribe()` again after rebooting the
  ESP32; the library does not persist subscriptions across reboots.
- `setCleanSession(cleanSession)` controls whether the broker starts a clean
  session on connect. When `true` (default), the broker does not remember
  subscriptions or queued messages across disconnects. When `false`, the broker
  resumes the session and delivers missed messages on reconnect. Call before
  `begin()` or anytime; takes effect on the next (re)connect. Clean session is
  only honored when a Last Will is configured, as PubSubClient 2.8.0 only
  exposes the clean-session flag on its will-aware `connect()` overloads.

- `subscribe(topic, qos)` remembers the topic and subscribes with the given
  QoS level (0, 1, or 2; defaults to 0). When connected, it attempts to send
  the subscription immediately and returns whether that packet was sent. If
  disconnected, it returns `false` but keeps the topic for the next connection.
  Remembered topics are restored after reconnects at their original QoS; call
  `subscribe()` again after rebooting the ESP32. This restores subscriptions
  only; messages sent while disconnected are not replayed by the library.
  Failed attempts are retried with a one-second delay. PubSubClient does not
  expose the broker's SUBACK result, so a successful return does not confirm
  broker authorization.
- `unsubscribe(topic)` sends an unsubscribe packet when connected and removes
  the topic from the local registry. It returns whether the packet was sent;
  when disconnected, it removes the local entry and returns `false`.
- `state()` returns the connection state reported by PubSubClient.
- `loop()` services the MQTT client; normally the background task calls this.
- `setWill(topic, payload, retain, qos)` configures a Last Will and Testament:
  if the client disconnects ungracefully, the broker publishes `payload` to
  `topic` (with the given retain and QoS). Call before `begin()` or anytime;
  it takes effect on the next (re)connect.
- `clearWill()` removes a previously set Last Will and Testament. After
  calling it, no will message is sent to the broker on the next (re)connect.
  Safe to call at any time; calling it before `setWill()` is a no-op.
- `setConnectionStateCallback(callback)` registers a function called with
  `true`/`false` whenever the broker connection transitions between connected
  and disconnected.
- `setReconnectInterval(milliseconds)` sets how long to wait between reconnect
  attempts when the broker is unreachable. Defaults to 5000 ms.
- `disconnect()` gracefully disconnects from the broker. It sends an MQTT
  DISCONNECT packet, does NOT trigger the Last Will, and suppresses automatic
  reconnection until `reconnect()` or `begin()` is called again. Safe to call
  when already disconnected (no-op).
- `isSubscribed(topic)` reports whether the topic is remembered and the
  SUBSCRIBE packet was sent while the connection is up. NOTE: PubSubClient
  2.8.0 does not expose SUBACK, so broker acceptance of a subscription cannot
  be confirmed at the protocol level; this returns the best available local
  state (packet sent + connection up). Remembered topics are restored
  automatically after reconnects.
