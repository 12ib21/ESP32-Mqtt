#include "ESP32-Mqtt.h"

Mqtt::Mqtt(const char* server, uint16_t port)
    : _client(_wifiClient),
      _server(server),
      _port(port),
      _user(nullptr),
      _password(nullptr),
      _clientId(),
      _taskHandle(nullptr) {}

Mqtt::Mqtt(const char* server, uint16_t port, const char* user,
           const char* password)
    : _client(_wifiClient),
      _server(server),
      _port(port),
      _user(user),
      _password(password),
      _clientId(),
      _taskHandle(nullptr) {}

void Mqtt::begin() {
  _client.setServer(_server, _port);
  startLoopTask();
}

void Mqtt::startLoopTask() {
  if (_taskHandle != nullptr) return;
  _client.setServer(_server, _port);
  xTaskCreate(loopTask, "mqttLoop", 4096, this, 3, &_taskHandle);
}

void Mqtt::stopLoopTask() {
  if (_taskHandle == nullptr) return;

  TaskHandle_t handle = _taskHandle;
  _taskHandle = nullptr;
  vTaskDelete(handle);
}

bool Mqtt::reconnect() {
  if (_client.connected()) return true;
  if (WiFi.status() != WL_CONNECTED) return false;
  if (_clientId.length() == 0) _clientId = WiFi.macAddress();

  if (_user != nullptr && _password != nullptr) {
    return _client.connect(_clientId.c_str(), _user, _password);
  }
  return _client.connect(_clientId.c_str());
}

void Mqtt::loop() { _client.loop(); }

void Mqtt::setClientId(const char* clientId) { _clientId = clientId; }

bool Mqtt::connected() { return _client.connected(); }

bool Mqtt::publish(const char* topic, const char* payload) {
  return _client.publish(topic, payload);
}

bool Mqtt::subscribe(const char* topic) { return _client.subscribe(topic); }

int Mqtt::state() { return _client.state(); }

void Mqtt::setCallback(MQTT_CALLBACK_SIGNATURE) {
  _client.setCallback(callback);
}

void Mqtt::loopTask(void* parameter) {
  Mqtt* mqtt = static_cast<Mqtt*>(parameter);
  unsigned long nextReconnectAt = 0;

  while (true) {
    if (mqtt->_client.connected()) {
      mqtt->loop();
    } else if (static_cast<long>(millis() - nextReconnectAt) >= 0) {
      mqtt->reconnect();
      nextReconnectAt = millis() + 5000;
    }

    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
}
