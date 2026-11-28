#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>

class Mqtt {
 public:
  Mqtt(const char* server, uint16_t port);
  Mqtt(const char* server, uint16_t port, const char* user,
       const char* password);

  void begin();
  void startLoopTask();
  void stopLoopTask();
  bool reconnect();
  void loop();
  void setClientId(const char* clientId);

  bool connected();
  bool publish(const char* topic, const char* payload);
  bool subscribe(const char* topic);
  int state();
  void setCallback(MQTT_CALLBACK_SIGNATURE);

 private:
  WiFiClient _wifiClient;
  PubSubClient _client;
  const char* _server;
  uint16_t _port;
  const char* _user;
  const char* _password;
  String _clientId;
  TaskHandle_t _taskHandle;

  static void loopTask(void* parameter);
};

using MqttClient = Mqtt;
using MQTT = Mqtt;
using MQTTClient = Mqtt;