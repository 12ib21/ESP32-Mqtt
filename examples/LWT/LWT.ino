#include <WiFi.h>
#include <ESP32-Mqtt.h>

const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Demo only: this public broker uses unencrypted MQTT. For real projects use
// a private broker with access controls; this wrapper does not provide TLS.
const char* MQTT_SERVER = "test.mosquitto.org";
const uint16_t MQTT_PORT = 1883;

const char* MQTT_TOPIC = "esp32-mqtt-demo/replace-with-your-id/message";
const char* WILL_TOPIC = "esp32-mqtt-demo/replace-with-your-id/status";

Mqtt mqtt(MQTT_SERVER, MQTT_PORT);

void onMessage(char* topic, byte* payload, unsigned int length) {
  Serial.print("Message on ");
  Serial.print(topic);
  Serial.print(": ");
  Serial.write(payload, length);
  Serial.println();
}

void onConnectionStateChange(bool connected) {
  Serial.print("MQTT connection state: ");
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

  mqtt.setCallback(onMessage);
  mqtt.setConnectionStateCallback(onConnectionStateChange);

  // Set a Last Will and Testament: if this device disconnects ungracefully
  // (power loss, crash, watchdog reset), the broker publishes "offline" to
  // the will topic so other clients can detect it. Set before begin() so it
  // takes effect on the first connect.
  mqtt.setWill(WILL_TOPIC, "offline", true, 0);

  // Uncomment to withdraw the will before connecting — no will message will
  // be sent even if this device later disconnects ungracefully.
  // mqtt.clearWill();

  if (!mqtt.begin()) {
    Serial.println("Failed to start MQTT loop task");
  }
}

void loop() {
  static unsigned long lastPublish = 0;
  if (millis() - lastPublish >= 5000) {
    lastPublish = millis();

    String payload = "Heartbeat; uptime ms = " + String(millis());
    if (mqtt.publish(MQTT_TOPIC, payload.c_str(), true)) {
      Serial.println("Heartbeat published");
    } else {
      Serial.println("Publish failed; will try again");
    }
  }

  delay(10);
}
