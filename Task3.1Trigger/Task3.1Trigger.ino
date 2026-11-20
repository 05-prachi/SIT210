#include <WiFiNINA.h>
#include <PubSubClient.h>
#include "arduino_secrets.h"

const char* ssid        = SECRET_SSID;
const char* password    = SECRET_PASS;
const char* mqtt_server = SECRET_MQTT_SERVER;
const int   mqtt_port   = 1883;
const char* mqtt_topic  = "linda/terrarium/light";

const bool INVERT_READING = false;

const int LDR_PIN = A0;
const unsigned long PUBLISH_INTERVAL = 10000;   // 10 seconds
unsigned long lastPublish = 0;

WiFiClient wifiClient;
PubSubClient client(wifiClient);

void connectWiFi() {
  Serial.print("Connecting to WiFi: ");
  Serial.println(ssid);
  while (WiFi.begin(ssid, password) != WL_CONNECTED) {
    Serial.print(".");
    delay(3000);
  }
  Serial.println();
  Serial.print("WiFi connected. Arduino IP: ");
  Serial.println(WiFi.localIP());
}

void connectMQTT() {
  while (!client.connected()) {
    Serial.print("Connecting to MQTT broker ");
    Serial.print(mqtt_server);
    Serial.print(" ... ");
    if (client.connect("terrarium-arduino")) {
      Serial.println("connected");
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" — retrying in 3 seconds");
      delay(3000);
    }
  }
}

int readLight() {
  long sum = 0;
  for (int i = 0; i < 10; i++) {          // average 10 samples to reduce noise
    sum += analogRead(LDR_PIN);
    delay(5);
  }
  int raw = sum / 10;
  return INVERT_READING ? (1023 - raw) : raw;
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  analogReadResolution(10);               // 0-1023
  connectWiFi();
  client.setServer(mqtt_server, mqtt_port);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (!client.connected()) connectMQTT();
  client.loop();

  unsigned long now = millis();
  if (now - lastPublish >= PUBLISH_INTERVAL) {
    lastPublish = now;

    int light = readLight();
    Serial.print("Light reading: ");
    Serial.println(light);

    client.publish(mqtt_topic, String(light).c_str());
  }
}