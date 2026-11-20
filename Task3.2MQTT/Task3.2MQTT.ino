#include <SPI.h>
#include <WiFiNINA.h>
#include <PubSubClient.h>
// #include "secrets.h"

#define SECRET_SSID "Prachi's iPhone"
#define SECRET_PASS "12341234"
#define SECRET_NAME "Prachi"

// the MQTT broker
const char* mqtt_server = "broker.emqx.io";
const int mqtt_port = 1883;
const char* topic_wave = "ES/Wave";
const char* topic_pat  = "ES/Pat";

WiFiClient wifiClient;
PubSubClient client(wifiClient);

// pins — corrected to match the circuit diagram
const int trigPin     = 8;
const int echoPin     = 9;
const int bathroomLed = 5;
const int hallwayLed  = 3;

// detection tuning
const int WAVE_THRESHOLD_CM  = 15;
const int PAT_THRESHOLD_CM   = 5;
const unsigned long PAT_HOLD_MS  = 800;
const unsigned long DEBOUNCE_MS  = 1500;

long duration;
int  distanceCm;

bool gestureInProgress    = false;
unsigned long gestureStartTime = 0;
unsigned long lastPublishTime  = 0;

void setup() {
  Serial.begin(9600);
  pinMode(trigPin, OUTPUT);
  pinMode(echoPin, INPUT);
  pinMode(bathroomLed, OUTPUT);
  pinMode(hallwayLed, OUTPUT);
  digitalWrite(bathroomLed, LOW);
  digitalWrite(hallwayLed, LOW);

  connectWiFi();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
}

void loop() {
  if (!client.connected()) {
    reconnectMQTT();
  }
  client.loop();

  distanceCm = getDistanceCm();
  handleGesture(distanceCm);

  delay(50);
}

// Distance sensing
int getDistanceCm() {
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  duration = pulseIn(echoPin, HIGH, 30000);
  if (duration == 0) return -1;
  return (int)(duration * 0.034 / 2);
}

// Gesture detection state machine
void handleGesture(int d) {
  bool isClose = (d > 0 && d < WAVE_THRESHOLD_CM);

  if (isClose && !gestureInProgress) {
    gestureInProgress = true;
    gestureStartTime  = millis();
  } else if (!isClose && gestureInProgress) {
    unsigned long heldFor = millis() - gestureStartTime;
    gestureInProgress = false;

    if (millis() - lastPublishTime < DEBOUNCE_MS) return;

    if (heldFor >= PAT_HOLD_MS) {
      publishPat();
    } else {
      publishWave();
    }
    lastPublishTime = millis();
  } else if (isClose && gestureInProgress) {
    unsigned long heldFor = millis() - gestureStartTime;
    if (heldFor >= PAT_HOLD_MS && millis() - lastPublishTime >= DEBOUNCE_MS) {
      publishPat();
      lastPublishTime   = millis();
      gestureInProgress = false;
    }
  }
}

void publishWave() {
  String msg = String(SECRET_NAME) + " waved";
  client.publish(topic_wave, msg.c_str());
  Serial.print("Published to ES/Wave: ");
  Serial.println(msg);
}

void publishPat() {
  String msg = String(SECRET_NAME) + " patted";
  client.publish(topic_pat, msg.c_str());
  Serial.print("Published to ES/Pat: ");
  Serial.println(msg);
}

void connectWiFi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(SECRET_SSID, SECRET_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("WiFi connected, IP: ");
  Serial.println(WiFi.localIP());
}

void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("Connecting to MQTT broker...");
    String clientId = "ArduinoClient-" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      Serial.println("connected");
      client.subscribe(topic_wave);
      client.subscribe(topic_pat);
      Serial.println("Subscribed to ES/Wave and ES/Pat");
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" retrying in 2s");
      delay(2000);
    }
  }
}

// MQTT message handler
void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }

  Serial.print("Message received on [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(message);

  if (String(topic) == topic_wave) {
    digitalWrite(bathroomLed, HIGH);
    digitalWrite(hallwayLed, HIGH);

  } else if (String(topic) == topic_pat) {
    digitalWrite(bathroomLed, LOW);
    digitalWrite(hallwayLed, LOW);
  }
}