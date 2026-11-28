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
      _subscriptions(),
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
      _subscriptions(),
      _clientMutex(xSemaphoreCreateRecursiveMutex()) {}

bool Mqtt::begin() { return startLoopTask(); }

bool Mqtt::startLoopTask() {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;
  if (_taskHandle != nullptr) return !_stopRequested;

  _client.setServer(_server, _port);
  _stopRequested = false;
  TaskHandle_t taskHandle = nullptr;
  if (xTaskCreate(loopTask, "mqttLoop", 4096, this, 3, &taskHandle) == pdPASS) {
    _taskHandle = taskHandle;
    return true;
  }
  return false;
}

void Mqtt::stopLoopTask() {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return;
  if (_taskHandle == nullptr) return;

  TaskHandle_t handle = _taskHandle;
  if (handle == xTaskGetCurrentTaskHandle()) {
    _stopRequested = true;
    return;
  }

  _taskHandle = nullptr;
  _stopRequested = false;
  vTaskDelete(handle);
}

bool Mqtt::reconnect() {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;
  if (_client.connected()) return restoreSubscriptions();
  if (WiFi.status() != WL_CONNECTED) return false;
  if (_clientId.length() == 0) _clientId = WiFi.macAddress();

  bool connected;
  if (_user != nullptr && _password != nullptr) {
    connected = _client.connect(_clientId.c_str(), _user, _password);
  } else {
    connected = _client.connect(_clientId.c_str());
  }

  if (!connected) return false;
  if (!markSubscriptionsPending()) return false;
  return restoreSubscriptions();
}

void Mqtt::loop() {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) _client.loop();
}

void Mqtt::setClientId(const char* clientId) {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) _clientId = clientId;
}

bool Mqtt::connected() {
  RecursiveMutexGuard lock(_clientMutex);
  return lock && _client.connected();
}

bool Mqtt::publish(const char* topic, const char* payload) {
  if (topic == nullptr || topic[0] == '\0' || payload == nullptr) return false;
  RecursiveMutexGuard lock(_clientMutex);
  return lock && _client.publish(topic, payload);
}

bool Mqtt::subscribe(const char* topic) {
  if (topic == nullptr || topic[0] == '\0') return false;
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;

  const uint16_t bufferSize = _client.getBufferSize();
  const size_t topicLength = strlen(topic);
  if (bufferSize < 9 || topicLength > bufferSize - 9) return false;

  Subscription* subscription = nullptr;
  for (Subscription& saved : _subscriptions) {
    if (saved.topic == topic) {
      subscription = &saved;
      break;
    }
  }

  if (subscription == nullptr) {
    _subscriptions.push_back({String(topic), false, false, 0});
    subscription = &_subscriptions.back();
  }

  subscription->unsubscribePending = false;
  const bool connected = _client.connected();
  subscription->packetSent = connected && _client.subscribe(topic);
  subscription->retryAt = subscription->packetSent ? 0 : millis() + 1000;
  return subscription->packetSent;
}

bool Mqtt::unsubscribe(const char* topic) {
  if (topic == nullptr || topic[0] == '\0') return false;
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;

  const uint16_t bufferSize = _client.getBufferSize();
  const size_t topicLength = strlen(topic);
  if (bufferSize < 9 || topicLength > bufferSize - 9) return false;

  size_t index = 0;
  while (index < _subscriptions.size() &&
         _subscriptions[index].topic != topic) {
    ++index;
  }

  if (!_client.connected()) {
    if (index < _subscriptions.size()) {
      _subscriptions.erase(_subscriptions.begin() + index);
    }
    return false;
  }

  const bool packetSent = _client.unsubscribe(topic);
  if (index == _subscriptions.size()) return packetSent;
  if (packetSent) {
    _subscriptions.erase(_subscriptions.begin() + index);
  } else {
    Subscription& subscription = _subscriptions[index];
    subscription.packetSent = false;
    subscription.unsubscribePending = true;
    subscription.retryAt = millis() + 1000;
  }
  return packetSent;
}

bool Mqtt::markSubscriptionsPending() {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;

  for (Subscription& subscription : _subscriptions) {
    subscription.packetSent = false;
    subscription.retryAt = 0;
  }

  return true;
}

bool Mqtt::restoreSubscriptions() {
  RecursiveMutexGuard lock(_clientMutex);
  if (!lock) return false;

  bool allPacketsSent = _client.connected();
  if (allPacketsSent) {
    for (size_t index = 0; index < _subscriptions.size();) {
      Subscription& subscription = _subscriptions[index];
      if (subscription.unsubscribePending) {
        if (static_cast<long>(millis() - subscription.retryAt) >= 0) {
          if (_client.unsubscribe(subscription.topic.c_str())) {
            _subscriptions.erase(_subscriptions.begin() + index);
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
        subscription.packetSent = _client.subscribe(subscription.topic.c_str());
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

void Mqtt::setCallback(MQTT_CALLBACK_SIGNATURE) {
  RecursiveMutexGuard lock(_clientMutex);
  if (lock) _client.setCallback(callback);
}

bool Mqtt::stopRequested() {
  RecursiveMutexGuard lock(_clientMutex);
  return !lock || _stopRequested;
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
    if (mqtt->connected()) {
      mqtt->loop();
      if (!mqtt->stopRequested()) mqtt->restoreSubscriptions();
    } else if (static_cast<long>(millis() - nextReconnectAt) >= 0) {
      mqtt->reconnect();
      nextReconnectAt = millis() + 5000;
    }

    if (mqtt->stopRequested()) break;
    vTaskDelay(10 / portTICK_PERIOD_MS);
  }

  mqtt->taskStopped();
  vTaskDelete(nullptr);
}
