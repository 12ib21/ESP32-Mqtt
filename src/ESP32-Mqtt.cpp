#include "ESP32-Mqtt.h"

namespace {
class RecursiveMutexGuard {
 public:
  explicit RecursiveMutexGuard(SemaphoreHandle_t mutex)
      : _mutex(mutex),
        _locked(mutex != nullptr &&
                xSemaphoreTakeRecursive(mutex, portMAX_DELAY) == pdTRUE) {}

  ~RecursiveMutexGuard() {
    if (_locked) xSemaphoreGiveRecursive(_mutex);
  }

  explicit operator bool() const { return _locked; }

 private:
  SemaphoreHandle_t _mutex;
  bool _locked;
};
}  // namespace

Mqtt::Mqtt(const char* server, uint16_t port)
    : _client(_wifiClient),
      _server(server),
      _port(port),
      _user(nullptr),
      _password(nullptr),
      _clientId(),
      _taskHandle(nullptr),
      _stopRequested(false),
      _subscriptionCount(0),
      _willRetain(false),
      _willQos(0),
      _willSet(false),
      _connectionStateCallback(nullptr),
      _wasConnected(false),
      _reconnectInterval(5000),
      _cleanSession(true),
      _connecting(false),
      _disconnectRequested(false),
      _taskStackSize(4096),
      _clientMutex(xSemaphoreCreateRecursiveMutex()) {}

Mqtt::Mqtt(const char* server, uint16_t port, const char* user,
           const char* password)
    : _client(_wifiClient),
      _server(server),
      _port(port),
      _user(user),
      _password(password),
      _clientId(),
      _taskHandle(nullptr),
      _stopRequested(false),
      _subscriptionCount(0),
      _willRetain(false),
      _willQos(0),
      _willSet(false),
      _connectionStateCallback(nullptr),
      _wasConnected(false),
      _reconnectInterval(5000),
      _cleanSession(true),
      _connecting(false),
      _disconnectRequested(false),
      _taskStackSize(4096),
      _clientMutex(xSemaphoreCreateRecursiveMutex()) {}

Mqtt::~Mqtt() {
  // Stop the background task and wait for it to fully exit before releasing
  // the mutex, so the task can never dereference this object after it is
  // destroyed.
  stopLoopTask();
  if (_clientMutex != nullptr) {
    vSemaphoreDelete(_clientMutex);
    _clientMutex = nullptr;
  }
}

bool Mqtt::begin() { return startLoopTask(); }

bool Mqtt::startLoopTask() {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;
  // Always (re)apply the broker address, even when a task is already running,
  // so repeated begin() calls cannot leave a stale server/port in place.
  _client.setServer(_server, _port);
  if (_taskHandle != nullptr) return !_stopRequested;

  _stopRequested = false;
  _disconnectRequested = false;
  TaskHandle_t taskHandle = nullptr;
  if (xTaskCreate(loopTask, "mqttLoop", _taskStackSize, this, 3, &taskHandle) == pdPASS) {
    _taskHandle = taskHandle;
    return true;
  }
  return false;
}

void Mqtt::stopLoopTask() {
  TaskHandle_t handle = nullptr;
  {
    RecursiveMutexGuard lock(_clientMutex);
    if (!lock) return;
    if (_taskHandle == nullptr) return;

    handle = _taskHandle;
    if (handle == xTaskGetCurrentTaskHandle()) {
      _stopRequested = true;
      return;
    }

    _stopRequested = true;
    // Keep _taskHandle set until the task signals exit in taskStopped(); release
    // the mutex before waiting so the task can acquire it there.
  }

  // Wait for the background task to actually exit before returning, so callers
  // (e.g. the destructor) can safely destroy the object afterwards. Cap the
  // wait so a stuck task (e.g. blocked inside PubSubClient) cannot hang
  // stopLoopTask() — and thus the destructor — indefinitely.
  const unsigned long stopWaitMs = 5000;
  const unsigned long stopWaitStart = millis();
  while (_taskHandle != nullptr &&
         static_cast<long>(millis() - stopWaitStart) < static_cast<long>(stopWaitMs)) {
    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
  if (_taskHandle != nullptr) {
    // Timed out: the task did not signal exit. Log and let it clean itself up
    // via taskStopped() on its next cycle rather than deadlocking here.
    Serial.println(F("MQTT: loop task did not exit in time"));
  }
}

bool Mqtt::reconnect() {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;
  // An explicit reconnect() cancels a prior deliberate disconnect().
  _disconnectRequested = false;
  if (_client.connected()) return restoreSubscriptionsLocked();
  if (WiFi.status() != WL_CONNECTED) return false;
  if (_clientId.length() == 0) _clientId = WiFi.macAddress();

  _connecting = true;
  bool connected;
  if (_willSet) {
    if (_user != nullptr && _password != nullptr) {
      connected = _client.connect(_clientId.c_str(), _user, _password,
                                  _willTopic.c_str(), _willQos, _willRetain,
                                  _willPayload.c_str(), _cleanSession);
    } else {
      connected = _client.connect(_clientId.c_str(), _willTopic.c_str(),
                                  _willQos, _willRetain,
                                  _willPayload.c_str());
    }
  } else if (_user != nullptr && _password != nullptr) {
    connected = _client.connect(_clientId.c_str(), _user, _password);
  } else {
    connected = _client.connect(_clientId.c_str());
  }
  _connecting = false;

  if (!connected) return false;
  // Re-establish every remembered subscription after reconnect, regardless of
  // cleanSession:
  //   - cleanSession=true: broker cleared all subscriptions on disconnect, so
  //     we MUST re-subscribe or the topics are lost.
  //   - cleanSession=false: broker remembers subscriptions across reconnects,
  //     but re-subscribing is harmless (SUBSCRIBE for an already-known topic is
  //     idempotent per MQTT 3.1.2) and protects against broker restarts or
  //     session expiry where the broker may have forgotten them.
  if (!markSubscriptionsPendingLocked()) return false;
  return restoreSubscriptionsLocked();
}

void Mqtt::loop() {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) _client.loop();
}

void Mqtt::setClientId(const char* clientId) {
  if (clientId == nullptr) return;
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) _clientId = clientId;
}

bool Mqtt::connected() {
  RecursiveMutexGuard lock(_clientMutex);
  return lock && _client.connected();
}

void Mqtt::disconnect() {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return;
  _disconnectRequested = true;
  _client.disconnect();
}

bool Mqtt::publish(const char* topic, const char* payload) {
  return publish(topic, payload, false);
}

bool Mqtt::publish(const char* topic, const char* payload, bool retain) {
  if (topic == nullptr || topic[0] == '\0' || payload == nullptr) return false;
  RecursiveMutexGuard lock(_clientMutex);
  return lock && _client.publish(topic, payload, retain);
}

bool Mqtt::publish(const char* topic, const uint8_t* payload, size_t length,
                   bool retain) {
  if (topic == nullptr || topic[0] == '\0' || payload == nullptr ||
      length == 0) {
    return false;
  }
  RecursiveMutexGuard lock(_clientMutex);
  return lock && _client.publish(topic, payload, length, retain);
}

bool Mqtt::subscribe(const char* topic, uint8_t qos) {
  if (topic == nullptr || topic[0] == '\0') return false;
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;

  const uint16_t bufferSize = _client.getBufferSize();
  const size_t topicLength = strlen(topic);
  if (bufferSize < 9 || topicLength > bufferSize - 9) return false;

  size_t index = 0;
  while (index < _subscriptionCount &&
         _subscriptions[index].topic != topic) {
    ++index;
  }

  const bool found = index < _subscriptionCount;
  if (!found) {
    if (_subscriptionCount >= kMaxSubscriptions) return false;
    index = _subscriptionCount;
    _subscriptions[index] = Subscription{String(topic), qos, false, false, 0};
    ++_subscriptionCount;
  }

  Subscription& subscription = _subscriptions[index];
  subscription.unsubscribePending = false;
  const bool connected = _client.connected();
  subscription.packetSent = connected && _client.subscribe(topic, qos);
  subscription.retryAt = subscription.packetSent ? 0 : millis() + 1000;
  return subscription.packetSent;
}

bool Mqtt::unsubscribe(const char* topic) {
  if (topic == nullptr || topic[0] == '\0') return false;
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;

  const uint16_t bufferSize = _client.getBufferSize();
  const size_t topicLength = strlen(topic);
  if (bufferSize < 9 || topicLength > bufferSize - 9) return false;

  size_t index = 0;
  while (index < _subscriptionCount &&
         _subscriptions[index].topic != topic) {
    ++index;
  }

  if (!_client.connected()) {
    if (index < _subscriptionCount) {
      Subscription& subscription = _subscriptions[index];
      subscription.unsubscribePending = true;
      subscription.packetSent = false;
      subscription.retryAt = millis() + 1000;
    }
    return false;
  }

  const bool packetSent = _client.unsubscribe(topic);
  if (index == _subscriptionCount) return packetSent;
  if (packetSent) {
    for (size_t move = index + 1; move < _subscriptionCount; ++move) {
      _subscriptions[move - 1] = _subscriptions[move];
    }
    --_subscriptionCount;
  } else {
    Subscription& subscription = _subscriptions[index];
    subscription.packetSent = false;
    subscription.unsubscribePending = true;
    subscription.retryAt = millis() + 1000;
  }
  return packetSent;
}

bool Mqtt::isSubscribed(const char* topic) {
  if (topic == nullptr || topic[0] == '\0') return false;
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;
  for (size_t index = 0; index < _subscriptionCount; ++index) {
    if (_subscriptions[index].topic == topic) {
      // Best available signal: SUBSCRIBE packet sent and connection currently
      // up. NOTE: PubSubClient 2.8.0 does not expose SUBACK, so broker
      // acceptance cannot be confirmed at the protocol level.
      return _subscriptions[index].packetSent && _client.connected();
    }
  }
  return false;
}

bool Mqtt::markSubscriptionsPending() {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;
  return markSubscriptionsPendingLocked();
}

bool Mqtt::markSubscriptionsPendingLocked() {
  for (size_t index = 0; index < _subscriptionCount; ++index) {
    _subscriptions[index].packetSent = false;
    _subscriptions[index].retryAt = 0;
  }

  return true;
}

bool Mqtt::restoreSubscriptions() {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;
  return restoreSubscriptionsLocked();
}

bool Mqtt::restoreSubscriptionsLocked() {
  bool allPacketsSent = _client.connected();
  if (allPacketsSent) {
    for (size_t index = 0; index < _subscriptionCount;) {
      Subscription& subscription = _subscriptions[index];
      if (subscription.unsubscribePending) {
        if (static_cast<long>(millis() - subscription.retryAt) >= 0) {
          if (_client.unsubscribe(subscription.topic.c_str())) {
            for (size_t move = index + 1; move < _subscriptionCount; ++move) {
              _subscriptions[move - 1] = _subscriptions[move];
            }
            --_subscriptionCount;
            continue;
          }
          subscription.retryAt = millis() + 1000;
        }
        allPacketsSent = false;
        ++index;
        continue;
      }

      if (!subscription.packetSent &&
          static_cast<long>(millis() - subscription.retryAt) >= 0) {
        // Only attempt to (re)subscribe while connected; when offline the
        // topic stays in the registry and restoreSubscriptions() retries
        // automatically once reconnect() brings the connection back up.
        if (_client.connected()) {
          subscription.packetSent =
              _client.subscribe(subscription.topic.c_str(), subscription.qos);
        }
        subscription.retryAt = subscription.packetSent ? 0 : millis() + 1000;
      }
      allPacketsSent = allPacketsSent && subscription.packetSent;
      ++index;
    }
  }

  return allPacketsSent;
}

int Mqtt::state() {
  RecursiveMutexGuard lock(_clientMutex);
  return lock ? _client.state() : MQTT_DISCONNECTED;
}

bool Mqtt::setWill(const char* topic, const char* payload, bool retain,
                   uint8_t qos) {
  if (topic == nullptr || topic[0] == '\0') return false;
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;
  _willTopic = topic;
  _willPayload = payload ? payload : "";
  _willRetain = retain;
  _willQos = qos;
  _willSet = true;
  return true;
}

void Mqtt::clearWill() {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) {
    _willTopic = "";
    _willPayload = "";
    _willRetain = false;
    _willQos = 0;
    _willSet = false;
  }
}

void Mqtt::setReconnectInterval(unsigned long milliseconds) {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) _reconnectInterval = milliseconds;
}

void Mqtt::setCleanSession(bool cleanSession) {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) _cleanSession = cleanSession;
}

bool Mqtt::isConnecting() {
  RecursiveMutexGuard lock(_clientMutex);
  return lock && _connecting;
}

void Mqtt::setTaskStackSize(size_t stackSize) {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) _taskStackSize = stackSize;
}

bool Mqtt::setBufferSize(uint16_t size) {
  RecursiveMutexGuard lock(_clientMutex);
  return lock && _client.setBufferSize(size);
}

bool Mqtt::setKeepAlive(uint16_t seconds) {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;
  _client.setKeepAlive(seconds);
  return true;
}

bool Mqtt::setSocketTimeout(uint16_t seconds) {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;
  _client.setSocketTimeout(seconds);
  return true;
}

void Mqtt::setConnectionStateCallback(ConnectionStateCallback callback) {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) _connectionStateCallback = callback;
}

void Mqtt::setCallback(MQTT_CALLBACK_SIGNATURE) {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) _client.setCallback(callback);
}

bool Mqtt::stopRequested() {
  RecursiveMutexGuard lock(_clientMutex);
  // Fail-safe: if we can't acquire the mutex (deadlock, priority inversion),
  // assume we should stop rather than risk running with inconsistent state.
  return !lock || _stopRequested;
}

bool Mqtt::disconnectRequested() {
  RecursiveMutexGuard lock(_clientMutex);
  // Fail-safe: if we can't acquire the mutex, assume we are NOT in a
  // deliberate disconnect so reconnection is not spuriously suppressed.
  return lock && _disconnectRequested;
}

void Mqtt::taskStopped() {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock && _taskHandle == xTaskGetCurrentTaskHandle()) {
    _taskHandle = nullptr;
    _stopRequested = false;
  }
}

void Mqtt::loopTask(void* parameter) {
  Mqtt* mqtt = static_cast<Mqtt*>(parameter);
  unsigned long nextReconnectAt = 0;

  while (!mqtt->stopRequested()) {
    const bool connected = mqtt->connected();
    if (connected && !mqtt->_wasConnected) {
      mqtt->_wasConnected = true;
      ConnectionStateCallback cb = nullptr;
      {
        RecursiveMutexGuard lock(mqtt->_clientMutex);
        if (lock) cb = mqtt->_connectionStateCallback;
      }
      if (cb) cb(true);
    } else if (!connected && mqtt->_wasConnected) {
      mqtt->_wasConnected = false;
      ConnectionStateCallback cb = nullptr;
      {
        RecursiveMutexGuard lock(mqtt->_clientMutex);
        if (lock) cb = mqtt->_connectionStateCallback;
      }
      if (cb) cb(false);
    }

    if (connected) {
      mqtt->loop();
      // Restore any subscriptions that failed to send earlier (marked with
      // retryAt in the past) and re-confirm all remembered subscriptions.
      // Runs every loop iteration while connected so subscriptions recover
      // even if an earlier SUBSCRIBE packet was lost. This happens regardless
      // of cleanSession: with cleanSession=false the broker remembers topics,
      // but re-subscribing is idempotent and guards against broker restarts.
      if (!mqtt->stopRequested()) mqtt->restoreSubscriptions();
    } else if (!mqtt->disconnectRequested() &&
               static_cast<long>(millis() - nextReconnectAt) >= 0) {
      mqtt->reconnect();
      nextReconnectAt = millis() + mqtt->_reconnectInterval;
    }

    if (mqtt->stopRequested()) break;
    vTaskDelay(10 / portTICK_PERIOD_MS);
  }

  mqtt->_wasConnected = false;
  mqtt->taskStopped();
  vTaskDelete(nullptr);
}
