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

// A packed sensor reading sent as raw bytes instead of a text string. No
// String allocation, no null terminator — just the raw bytes on the wire.
struct __attribute__((packed)) SensorReading {
  float temperature;  // degrees Celsius
  float humidity;     // percent relative humidity
  uint32_t uptime_ms;
};

void onMessage(char* topic, byte* payload, unsigned int length) {
  Serial.print("Incoming on ");
  Serial.print(topic);
  Serial.print(": ");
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

  // Tune the background task and PubSubClient internals before calling
  // begin(). These can also be changed at any time, but only take effect on
  // the next (re)connect.
  mqtt.setTaskStackSize(8192);      // larger stack for heavy callbacks (JSON, etc.)
  mqtt.setBufferSize(512);          // larger MQTT packet buffer
  mqtt.setKeepAlive(30);            // broker ping every 30 s
  mqtt.setSocketTimeout(10);        // socket timeout after 10 s
  mqtt.setCleanSession(false);

  mqtt.setCallback(onMessage);
  mqtt.setConnectionStateCallback(onConnectionStateChange);

  if (!mqtt.begin()) {
    Serial.println("Failed to start MQTT loop task");
  }
}

void loop() {
  // Monitor connection state without blocking the background task.
  static unsigned long lastState = 0;
  if (millis() - lastState >= 5000) {
    lastState = millis();
    Serial.print("state=");
    Serial.print(mqtt.state());
    Serial.print(" connected=");
    Serial.println(mqtt.connected() ? "yes" : "no");
  }

  // Publish a packed binary sensor reading as raw bytes every 10 seconds.
  static unsigned long lastPublish = 0;
  if (millis() - lastPublish >= 10000) {
    lastPublish = millis();

    SensorReading reading;
    reading.temperature = 22.5f;
    reading.humidity = 45.0f;
    reading.uptime_ms = millis();

    if (mqtt.publish(MQTT_TOPIC,
                     reinterpret_cast<const uint8_t*>(&reading),
                     sizeof(reading), true)) {
      Serial.println("Published binary sensor reading");
    } else {
      Serial.println("Publish failed; will retry");
    }
  }

  // Demonstrate stopLoopTask() / begin() lifecycle: stop the background
  // task after ~2 minutes, wait, then restart it.
  static bool stopped = false;
  if (!stopped && millis() >= 120000) {
    stopped = true;
    Serial.println("Stopping MQTT loop task...");
    mqtt.stopLoopTask();
    delay(2000);
    Serial.println("Restarting MQTT loop task...");
    mqtt.begin();
  }

  delay(10);
}
