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

// Fired whenever the broker connection transitions between connected and
// disconnected. Use it to react to connection state changes (e.g. toggle an
// LED, pause publishing, or re-subscribe to topics).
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
  // Get notified when the broker connection comes up or goes down.
  mqtt.setConnectionStateCallback(onConnectionStateChange);
  // Starts the background MQTT loop and automatic reconnect attempts.
  if (!mqtt.begin()) {
    Serial.println("Failed to start MQTT loop task");
  }
}

void loop() {
  // Wait for the first connection before registering the topic. The library
  // remembers it and restores it automatically after later reconnects.
  static bool subscriptionRequested = false;
  if (!subscriptionRequested && mqtt.connected()) {
    subscriptionRequested = true;
    // Subscribe at QoS 1 so the broker retries until the subscription is
    // acknowledged. Use QoS 0 for non-critical topics, QoS 2 for commands
    // that must be acted on exactly once.
    if (mqtt.subscribe(MQTT_TOPIC, 1)) {
      Serial.print("Subscribed to topic: ");
      Serial.println(MQTT_TOPIC);
    } else {
      Serial.println("Subscription request failed; library will retry");
    }
  }

  delay(100);
}
