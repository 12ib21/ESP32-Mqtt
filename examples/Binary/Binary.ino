#include <WiFi.h>
#include <ESP32-Mqtt.h>

const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Demo only: this public broker uses unencrypted MQTT. For real projects use
// a private broker with access controls; this wrapper does not provide TLS.
const char* MQTT_SERVER = "test.mosquitto.org";
const uint16_t MQTT_PORT = 1883;

const char* MQTT_TOPIC = "esp32-mqtt-demo/replace-with-your-id/sensor";

Mqtt mqtt(MQTT_SERVER, MQTT_PORT);

// A small packed sensor reading sent as raw bytes instead of a text string.
// Packed so the layout is deterministic on the wire.
struct __attribute__((packed)) SensorReading {
  float temperature;  // degrees Celsius
  float humidity;     // percent relative humidity
  uint32_t uptime_ms;
};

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

  if (!mqtt.begin()) {
    Serial.println("Failed to start MQTT loop task");
  }
}

void loop() {
  static unsigned long lastPublish = 0;
  if (millis() - lastPublish >= 5000) {
    lastPublish = millis();

    // Build a binary payload from a packed struct. No String allocation, no
    // null terminator needed — just the raw bytes go over the wire.
    SensorReading reading;
    reading.temperature = 22.5f;
    reading.humidity = 45.0f;
    reading.uptime_ms = millis();

    if (mqtt.publish(MQTT_TOPIC, reinterpret_cast<const uint8_t*>(&reading),
                     sizeof(reading), true)) {
      Serial.println("Binary sensor reading published");
    } else {
      Serial.println("Publish failed; will try again");
    }
  }

  delay(10);
}
