#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <freertos/semphr.h>
#include <vector>

class Mqtt {
 public:
  Mqtt(const char* server, uint16_t port);
  Mqtt(const char* server, uint16_t port, const char* user,
       const char* password);

  bool begin();
  bool startLoopTask();
  void stopLoopTask();
  bool reconnect();
  void loop();
  void setClientId(const char* clientId);

  bool connected();
  bool publish(const char* topic, const char* payload);
  bool subscribe(const char* topic);
  bool unsubscribe(const char* topic);
  int state();
  void setCallback(MQTT_CALLBACK_SIGNATURE);

 private:
  struct Subscription {
    String topic;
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
  std::vector<Subscription> _subscriptions;
  SemaphoreHandle_t _clientMutex;

  bool markSubscriptionsPending();
  bool restoreSubscriptions();
  bool stopRequested();
  void taskStopped();
  static void loopTask(void* parameter);
};

using MqttClient = Mqtt;
using MQTT = Mqtt;
using MQTTClient = Mqtt;