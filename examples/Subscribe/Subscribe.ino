#include <WiFi.h>
#include <ESP32-Mqtt.h>

const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Demo only: this public broker uses unencrypted MQTT. For real projects use
// a private broker with access controls; this wrapper does not provide TLS.
const char* MQTT_SERVER = "test.mosquitto.org";
const uint16_t MQTT_PORT = 1883;

// Set this to the same topic used by the Publish example.
const char* MQTT_TOPIC = "esp32-mqtt-demo/replace-with-your-id/message";

Mqtt mqtt(MQTT_SERVER, MQTT_PORT);

void onMessage(char* topic, byte* payload, unsigned int length) {
  Serial.print("Message on ");
  Serial.print(topic);
  Serial.print(": ");
  // MQTT payloads are byte arrays and are not necessarily null-terminated.
  Serial.write(payload, length);
  Serial.println();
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
  // Starts the background MQTT loop and automatic reconnect attempts.
  mqtt.begin();
}

void loop() {
  // Subscriptions are lost on reconnect, so subscribe whenever connected
  // and retry if a subscription attempt fails.
  static bool subscribed = false;
  if (!mqtt.connected()) {
    subscribed = false;
  } else if (!subscribed) {
    subscribed = mqtt.subscribe(MQTT_TOPIC);
    if (subscribed) {
      Serial.print("Subscribed to topic: ");
      Serial.println(MQTT_TOPIC);
    }
  }

  delay(100);
}
