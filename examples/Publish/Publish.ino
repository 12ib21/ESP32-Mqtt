#include <WiFi.h>
#include <ESP32-Mqtt.h>

const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Demo only: this public broker uses unencrypted MQTT. For real projects use
// a private broker with access controls; this wrapper does not provide TLS.
const char* MQTT_SERVER = "test.mosquitto.org";
const uint16_t MQTT_PORT = 1883;

// Use the same topic in Subscribe. Change the ID to keep your messages separate.
const char* MQTT_TOPIC = "esp32-mqtt-demo/replace-with-your-id/message";

Mqtt mqtt(MQTT_SERVER, MQTT_PORT);

void setup() {
  Serial.begin(115200);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi connected");

  // Starts the background MQTT loop and automatic reconnect attempts.
  if (!mqtt.begin()) {
    Serial.println("Failed to start MQTT loop task");
  }
  Serial.print("Publishing to topic: ");
  Serial.println(MQTT_TOPIC);
}

void loop() {
  static unsigned long lastPublish = 0;
  if (millis() - lastPublish >= 5000) {
    lastPublish = millis();

    String payload = "Hello from ESP32; uptime ms = " + String(millis());
    // Publish with retain=true so new subscribers immediately receive the
    // last known value even if they connect after this message was sent.
    if (mqtt.publish(MQTT_TOPIC, payload.c_str(), true)) {
      Serial.println("Message published (retained)");
    } else {
      // The background task may still be connecting; the next publish retries.
      Serial.println("Publish failed; will try again");
    }
  }

  delay(10);
}
