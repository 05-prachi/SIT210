#include <WiFiNINA.h>         // WiFi library for the Nano 33 IoT
#include <PubSubClient.h>     // MQTT client library
#include <Wire.h>             // I2C communication library (used by BH1750)
#include <BH1750.h>           // library for BH1750 ambient light sensor
#include "arduino_secrets.h"  // defines SECRET_SSID, SECRET_PASS and SECRET_MQTT_SERVER

// WiFi and MQTT settings (configuration)
const char *ssid = SECRET_SSID;                 // WiFi network name (from arduino_secrets.h)
const char *password = SECRET_PASS;             // WiFi password (from arduino_secrets.h)
const char *mqtt_server = SECRET_MQTT_SERVER;   // MQTT broker address (from arduino_secrets.h)
const int mqtt_port = 1883;                     // default unencrypted MQTT port
const char *mqtt_topic = "linda/terrarium/light";   // topic the light level is published to

// timing settings (configuration)
const unsigned long PUBLISH_INTERVAL = 10000; // 10 seconds between each published reading
unsigned long lastPublish = 0;                // time (ms) of the last published reading

BH1750 lightMeter;              // creates BH1750 light sensor object (default address 0x23)
WiFiClient wifiClient;          // WiFi client used by the MQTT client
PubSubClient client(wifiClient);   // MQTT client that runs on top of the WiFi client

// handles the WiFi connection (keeps retrying until connected)
void connectWiFi()
{
  Serial.print("Connecting to WiFi: ");
  Serial.println(ssid);    // print the target network name

  int status = WL_IDLE_STATUS;
  // keep retrying until the connection is made
  while (status != WL_CONNECTED)
  {
    status = WiFi.begin(ssid, password);   // connect to the WPA/WPA2 network
    Serial.print("Status: ");
    Serial.println(status);
    delay(10000); // give it time to finish authenticating
  }

  // confirm the connection and show the assigned IP address
  Serial.println();
  Serial.print("WiFi connected. Arduino IP: ");
  Serial.println(WiFi.localIP());
}

// handles the MQTT broker connection (keeps retrying until connected)
void connectMQTT()
{
  while (!client.connected())
  {
    Serial.print("Connecting to MQTT broker ");
    Serial.print(mqtt_server);
    Serial.print(" ... ");
    // connect using a fixed client ID
    if (client.connect("terrarium-arduino"))
    {
      Serial.println("connected");
    }
    else
    {
      // print the error code (rc) and retry after 3 seconds
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" - retrying in 3 seconds");
      delay(3000);
    }
  }
}

void setup()
{
  Serial.begin(115200);   // initialize serial communication at 115200 baud for debugging
  unsigned long start = millis();
  while (!Serial && millis() - start < 5000)
    ; // wait up to 5 s for the monitor

  Wire.begin();   // initialize the I2C bus
  // initialize BH1750 in continuous high-resolution mode
  if (lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE))
  {
    Serial.println("BH1750 initialised");
  }
  else
  {
    // the sensor did not respond, so stop here
    Serial.println("BH1750 not found - check wiring!");
    while (true)
      delay(1000);
  }

  connectWiFi();                                  // connect to WiFi first
  client.setServer(mqtt_server, mqtt_port);       // tell the MQTT client which broker to use
}

void loop()
{
  if (WiFi.status() != WL_CONNECTED) connectWiFi();   // reconnect to WiFi if the link dropped
  if (!client.connected())
    connectMQTT();    // reconnect to the broker if the connection dropped
  client.loop();      // keep the MQTT connection alive

  // publish a reading every PUBLISH_INTERVAL without blocking the loop
  unsigned long now = millis();
  if (now - lastPublish >= PUBLISH_INTERVAL)
  {
    lastPublish = now;   // record when this reading was taken

    // read light level in lux
    float lux = lightMeter.readLightLevel();
    // a negative value means the read failed
    if (lux < 0)
    {
      Serial.println("BH1750 read error");
      return;   // exit early and try again at the next interval
    }

    // print the reading to the Serial Monitor
    Serial.print("Light: ");
    Serial.print(lux);
    Serial.println(" lx");

    String payload = String(lux, 1); // e.g. "245.8"
    client.publish(mqtt_topic, payload.c_str());   // send the reading to the broker
  }
}
