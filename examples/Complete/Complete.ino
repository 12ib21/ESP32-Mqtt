#include <WiFi.h>
#include <ESP32-Mqtt.h>

const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Demo only: this public broker uses unencrypted MQTT. For real projects use
// a private broker with access controls; this wrapper does not provide TLS.
const char* MQTT_SERVER = "test.mosquitto.org";
const uint16_t MQTT_PORT = 1883;

// Use the same topic in another sketch to see messages arrive. Change the ID
// to keep your messages separate from other users of the public broker.
const char* MQTT_TOPIC = "esp32-mqtt-demo/replace-with-your-id/message";
const char* WILL_TOPIC = "esp32-mqtt-demo/replace-with-your-id/status";

// Fixed client ID so the broker recognizes this device across reconnects.
const char* CLIENT_ID = "esp32-mqtt-complete-demo";

Mqtt mqtt(MQTT_SERVER, MQTT_PORT);

void onMessage(char* topic, byte* payload, unsigned int length) {
  Serial.print("Incoming on ");
  Serial.print(topic);
  Serial.print(": ");
  // MQTT payloads are byte arrays and are not necessarily null-terminated.
  Serial.write(payload, length);
  Serial.println();
}

void onConnectionStateChange(bool connected) {
  Serial.print("MQTT: ");
  Serial.println(connected ? "CONNECTED" : "DISCONNECTED");
}

void setup() {
  Serial.begin(115200);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi connected");

  // Identify this device to the broker with a stable client ID.
  mqtt.setClientId(CLIENT_ID);

  // Persistent session: the broker remembers subscriptions and queued
  // messages across disconnects. Only takes effect when a will is also
  // configured (PubSubClient 2.8.0 exposes cleanSession only on the
  // will-aware connect() overload).
  mqtt.setCleanSession(false);

  // Wait 10 seconds between reconnect attempts instead of the default 5 s.
  mqtt.setReconnectInterval(10000);

  // Last Will: if this device disconnects ungracefully, the broker publishes
  // "offline" to the will topic so other clients can detect it. Required for
  // cleanSession=false to be honored by PubSubClient 2.8.0.
  mqtt.setWill(WILL_TOPIC, "offline", true, 0);

  mqtt.setCallback(onMessage);
  mqtt.setConnectionStateCallback(onConnectionStateChange);

  if (!mqtt.begin()) {
    Serial.println("Failed to start MQTT loop task");
  }
}

void loop() {
  // Connection diagnostics: report state and whether a reconnect is in
  // progress. Useful for driving a status LED or UI.
  static unsigned long lastReport = 0;
  if (millis() - lastReport >= 5000) {
    lastReport = millis();
    Serial.print("state=");
    Serial.print(mqtt.state());
    Serial.print(" connecting=");
    Serial.println(mqtt.isConnecting() ? "yes" : "no");
  }

  // Publish a retained message every 10 seconds so new subscribers receive
  // the last known value immediately.
  static unsigned long lastPublish = 0;
  if (millis() - lastPublish >= 10000) {
    lastPublish = millis();

    String payload = "uptime ms = " + String(millis());
    if (mqtt.publish(MQTT_TOPIC, payload.c_str(), true)) {
      Serial.println("Published retained message");
    } else {
      Serial.println("Publish failed; background task will retry");
    }
  }

  // Subscribe once connected at QoS 1. The library remembers the topic and
  // restores it automatically after reconnects; QoS 1 means the broker
  // retries until the subscription is acknowledged.
  static bool subscribed = false;
  if (!subscribed && mqtt.connected()) {
    subscribed = true;
    if (mqtt.subscribe(MQTT_TOPIC, 1)) {
      Serial.println("Subscribed at QoS 1");
    } else {
      Serial.println("Subscribe request queued; library will retry");
    }
  }

  delay(10);
}
