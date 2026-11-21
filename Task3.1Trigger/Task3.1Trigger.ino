#include <WiFiNINA.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <BH1750.h>
#include "arduino_secrets.h"

const char *ssid = SECRET_SSID;
const char *password = SECRET_PASS;
const char *mqtt_server = SECRET_MQTT_SERVER;
const int mqtt_port = 1883;
const char *mqtt_topic = "linda/terrarium/light";

const unsigned long PUBLISH_INTERVAL = 10000; // 10 seconds
unsigned long lastPublish = 0;

BH1750 lightMeter; // default address 0x23
WiFiClient wifiClient;
PubSubClient client(wifiClient);

void connectWiFi()
{
  Serial.print("Connecting to WiFi: ");
  Serial.println(ssid);

  int status = WL_IDLE_STATUS;
  while (status != WL_CONNECTED)
  {
    status = WiFi.begin(ssid, password);
    Serial.print("Status: ");
    Serial.println(status);
    delay(10000); // give it time to finish authenticating
  }

  Serial.println();
  Serial.print("WiFi connected. Arduino IP: ");
  Serial.println(WiFi.localIP());
}

void connectMQTT()
{
  while (!client.connected())
  {
    Serial.print("Connecting to MQTT broker ");
    Serial.print(mqtt_server);
    Serial.print(" ... ");
    if (client.connect("terrarium-arduino"))
    {
      Serial.println("connected");
    }
    else
    {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" - retrying in 3 seconds");
      delay(3000);
    }
  }
}

void setup()
{
  Serial.begin(115200);
  unsigned long start = millis();
  while (!Serial && millis() - start < 5000)
    ; // wait up to 5 s for the monitor

  Wire.begin();
  if (lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE))
  {
    Serial.println("BH1750 initialised");
  }
  else
  {
    Serial.println("BH1750 not found - check wiring!");
    while (true)
      delay(1000);
  }

  connectWiFi();
  client.setServer(mqtt_server, mqtt_port);
}

void loop()
{
  ˝ if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (!client.connected())
    connectMQTT();
  client.loop();

  unsigned long now = millis();
  if (now - lastPublish >= PUBLISH_INTERVAL)
  {
    lastPublish = now;

    float lux = lightMeter.readLightLevel();
    if (lux < 0)
    {
      Serial.println("BH1750 read error");
      return;
    }

    Serial.print("Light: ");
    Serial.print(lux);
    Serial.println(" lx");

    String payload = String(lux, 1); // e.g. "245.8"
    client.publish(mqtt_topic, payload.c_str());
  }
}