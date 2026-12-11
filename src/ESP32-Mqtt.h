#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <freertos/semphr.h>

class Mqtt {
 public:
  Mqtt(const char* server, uint16_t port);
  Mqtt(const char* server, uint16_t port, const char* user,
       const char* password);

  ~Mqtt();

  bool begin();
  bool startLoopTask();
  void stopLoopTask();
  bool reconnect();
  void loop();
  void setClientId(const char* clientId);

  bool connected();
  bool publish(const char* topic, const char* payload);
  bool publish(const char* topic, const char* payload, bool retain);

  // Publishes a raw binary payload. `length` bytes are sent; the payload is
  // not required to be null-terminated, so this works for structs, sensor
  // readings, or any binary data. The retain flag defaults to `false`.
  bool publish(const char* topic, const uint8_t* payload, size_t length,
               bool retain = false);

  bool subscribe(const char* topic, uint8_t qos = 0);
  bool unsubscribe(const char* topic);
  int state();
  void setCallback(MQTT_CALLBACK_SIGNATURE);

  // Last Will and Testament: stored here and applied to PubSubClient on every
  // reconnect attempt, before connect(). Call before begin() or anytime; the
  // will only takes effect at the next (re)connect.
  bool setWill(const char* topic, const char* payload, bool retain = false,
               uint8_t qos = 0);

  // Clears a previously set Last Will and Testament. After calling this, no
  // will is sent to the broker on the next (re)connect. Safe to call at any
  // time; calling it before setWill() is a no-op.
  void clearWill();

  // Connection state change callback: fired whenever the broker connection
  // transitions between connected and disconnected.
  typedef void (*ConnectionStateCallback)(bool connected);
  void setConnectionStateCallback(ConnectionStateCallback callback);

  // Sets how long to wait between reconnect attempts when the broker is
  // unreachable. Defaults to 5000 ms. Call before begin() or anytime; the
  // new interval takes effect on the next reconnect attempt.
  void setReconnectInterval(unsigned long milliseconds);

  // Sets whether the broker starts a clean session on connect. When `true`
  // (default), the broker does not remember subscriptions or queued messages
  // across disconnects. When `false`, the broker resumes the session and
  // delivers missed messages on reconnect.
  //
  // IMPORTANT: PubSubClient 2.8.0 only exposes the clean-session flag on its
  // will-aware connect() overload (8 arguments). This means `setCleanSession()`
  // only takes effect when a Last Will is also configured via `setWill()`.
  // Without a will, the clean-session flag is silently ignored by PubSubClient.
  // Call before begin() or anytime; takes effect on the next (re)connect.
  void setCleanSession(bool cleanSession);

  // Returns true while a reconnect attempt is actively in progress (inside
  // reconnect()). Useful for showing a "connecting…" state in UI code.
  bool isConnecting();

  // Gracefully disconnect from the broker. Sends an MQTT DISCONNECT packet,
  // does not trigger the Last Will, and suppresses automatic reconnection
  // until reconnect() or begin() is called again. Safe to call when already
  // disconnected (no-op).
  void disconnect();

  // Returns true if the topic is in the local subscription registry and the
  // SUBSCRIBE packet has been sent while the connection is up. NOTE: PubSubClient
  // 2.8.0 does not expose SUBACK, so this cannot confirm broker acceptance at
  // the protocol level; it reports the best available local state (packet sent
  // + connection up). Subscriptions are restored automatically after reconnects.
  bool isSubscribed(const char* topic);

  // Sets the FreeRTOS stack size (in bytes) for the background MQTT task.
  // Defaults to 4096. Increase if your callback does heavy work (JSON parsing,
  // extensive Serial printing, etc.). Must be called before begin().
  void setTaskStackSize(size_t stackSize);

  // Passthroughs to configure PubSubClient internals. Call before begin() for
  // setBufferSize(); setKeepAlive() and setSocketTimeout() can be changed at
  // any time but only take effect on the next (re)connect.
  bool setBufferSize(uint16_t size);
  bool setKeepAlive(uint16_t seconds);
  bool setSocketTimeout(uint16_t seconds);

 private:
  // Fixed cap on remembered subscriptions. Heap allocation is avoided so the
  // library works reliably on Arduino builds where exceptions are disabled.
  // 32 entries cost only ~1.5 KB of RAM on ESP32; raise this if you need more
  // topics and can spare the memory.
  static const size_t kMaxSubscriptions = 32;

  struct Subscription {
    String topic;
    uint8_t qos;
    bool packetSent;
    bool unsubscribePending;
    unsigned long retryAt;
  };

  WiFiClient _wifiClient;
  PubSubClient _client;
  const char* _server;
  uint16_t _port;
  const char* _user;
  const char* _password;
  String _clientId;
  TaskHandle_t _taskHandle;
  bool _stopRequested;
  Subscription _subscriptions[kMaxSubscriptions];
  size_t _subscriptionCount;
  SemaphoreHandle_t _clientMutex;

  // Last Will and Testament
  String _willTopic;
  String _willPayload;
  bool _willRetain;
  uint8_t _willQos;
  bool _willSet;

  // Connection state callback
  ConnectionStateCallback _connectionStateCallback;
  bool _wasConnected;

  // Reconnect interval
  unsigned long _reconnectInterval;

  // Clean session flag
  bool _cleanSession;

  // True while reconnect() is actively attempting a connect().
  bool _connecting;

  // True after a deliberate disconnect(); suppresses automatic reconnection
  // until reconnect() or begin() is called again.
  bool _disconnectRequested;

  // Stack size (bytes) for the background MQTT task.
  size_t _taskStackSize;

  bool markSubscriptionsPending();
  bool restoreSubscriptions();

  // Internal variants that assume the client mutex is already held. Used by
  // reconnect() to avoid redundant recursive-mutex acquisitions.
  bool markSubscriptionsPendingLocked();
  bool restoreSubscriptionsLocked();

  bool stopRequested();
  // True after disconnect() was called; suppresses automatic reconnection
  // until reconnect() or begin() is called again.
  bool disconnectRequested();
  void taskStopped();
  static void loopTask(void* parameter);
};

using MqttClient = Mqtt;
using MQTT = Mqtt;
using MQTTClient = Mqtt;
