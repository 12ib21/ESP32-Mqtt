#include <WiFi.h>
#include <ESP32-Mqtt.h>

const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Replace these with the address and credentials for your own MQTT broker.
// This example uses plain TCP: do not use real credentials on an untrusted
// network. The public test broker does not require or accept these credentials.
const char* MQTT_SERVER = "YOUR_BROKER_HOST";
const uint16_t MQTT_PORT = 1883;
const char* MQTT_USER = "YOUR_MQTT_USERNAME";
const char* MQTT_PASSWORD = "YOUR_MQTT_PASSWORD";
const char* MQTT_TOPIC = "esp32-mqtt-demo/replace-with-your-id/authenticated";

// The four-argument constructor enables username/password authentication.
Mqtt mqtt(MQTT_SERVER, MQTT_PORT, MQTT_USER, MQTT_PASSWORD);

void setup() {
  Serial.begin(115200);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi connected");

  // Set a Last Will and Testament: if this device disconnects ungracefully,
  // the broker will publish "offline" to the will topic so other clients can
  // detect it. Set before begin() so it takes effect on first connect.
  mqtt.setWill("esp32-mqtt-demo/status", "offline", true, 0);

  // The client task will connect using the configured MQTT credentials.
  if (!mqtt.begin()) {
    Serial.println("Failed to start MQTT loop task");
  }
}

void loop() {
  static unsigned long lastPublish = 0;
  if (millis() - lastPublish >= 5000) {
    lastPublish = millis();

    String payload = "Authenticated MQTT message; uptime ms = ";
    payload += millis();
    if (mqtt.publish(MQTT_TOPIC, payload.c_str())) {
      Serial.println("Message published");
    } else {
      Serial.println("Publish failed; check broker connection and credentials");
    }
  }

  delay(10);
}
