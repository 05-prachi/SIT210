#include "DHT.h"    // library for DHT temperature & humidity sensors
#include "arduino_secrets.h"    // contains WiFi credentials and ThingSpeak API keys
#include "ThingSpeak.h"   // library for sending data to ThingSpeak IoT platform
#include <BH1750.h>   // library for BH1750 ambient light sensor
#include <Wire.h>   // I2C communication library (used by BH1750)
#include <WiFiNINA.h>   // WiFi library 


int keyIndex = 0;   // network key index
unsigned long myChannelNumber = SECRET_CH_ID;   // ThingSpeak channel number (from secrets.h)
const char * myWriteAPIKey = SECRET_WRITE_APIKEY;   // ThingSpeak Write API key (from secrets.h)

WiFiClient client;    // WiFi client object used by ThingSpeak to make HTTP requests

// DHT22 sensor configuration
#define DHTPIN 4    // digital pin connected to the DHT22 data pin
#define DHTTYPE DHT22   // specifies the sensor model as DHT22
DHT dht(DHTPIN, DHTTYPE);   // creates DHT sensor object with the defined pin and type

BH1750 lightMeter;    // creates BH1750 light sensor object

// global variables to store the latest sensor readings
float temperature;    // temperature in Celsius from DHT22
float humidity;   // relative humidity (%) from DHT22
float light_level;    // ambient light level in lux from BH1750

void setup() {
  Serial.begin(115200);   // initialize serial communication at 115200 baud for debugging
  while (!Serial) {
      ; // wait for serial port to connect
    }
  dht.begin();    // initialize the DHT22 sensor
  wifi_connection();    // connect to WiFi before anything else
  ThingSpeak.begin(client);   // initialize ThingSpeak with the WiFi client
  light_sensor_setting();   // set up the BH1750 light sensor over I2C
   }

// handles WiFi connection and automatic reconnection if the link drops
void wifi_connection()
{
  // connect or reconnect to WiFi
  if(WiFi.status() != WL_CONNECTED){
    Serial.print("Attempting to connect to SSID: ");
    Serial.println(SECRET_SSID);    // print the target network name

    // keep retrying every 5 seconds until connected
    while(WiFi.status() != WL_CONNECTED){
      WiFi.begin(SECRET_SSID, SECRET_PASS);   // connect to WPA/WPA2 network
      Serial.print(".");
      delay(5000);     
        } 
    Serial.println("\nConnected.");   // confirm successful connection
    }
}

// reads temperature and humidity from the DHT22 sensor
void temperature_reading()
{
  // read humidity
  humidity = dht.readHumidity();

  // read temperature (in °C)
  temperature = dht.readTemperature();

  // check if the readings failed (sensor returns NaN on error)
  if (isnan(humidity) || isnan(temperature))
    {
      Serial.println("Failed to read from DHT22 sensor!");
      return;   // exit early
    }

  // print valid readings to Serial Monitor
  Serial.print("Humidity: ");
  Serial.print(humidity);
  Serial.print("%  Temperature: ");
  Serial.print(temperature);
  Serial.println("°C");
}

// initializes the BH1750 light sensor over the I2C bus
void light_sensor_setting()
{
  // initialize the I2C bus
  Wire.begin();

  // initialize BH1750 with default settings (continuous high-resolution mode)
  lightMeter.begin();

  Serial.println("BH1750 Test begin");
}

// reads the current ambient light level from the BH1750 sensor
void light_readings()
{
  // read light level in lux
  light_level = lightMeter.readLightLevel();

  Serial.print("Light: ");
  Serial.print(light_level);
  Serial.println(" lx");
}

// packages and sends all sensor data to the ThingSpeak cloud platform
void send_to_thingspeak()
{
  // set temperature in Field 1
  ThingSpeak.setField(1, temperature);

  // set light level in Field 2
  ThingSpeak.setField(2, light_level);

  // set humidity in Field 3
  ThingSpeak.setField(3, humidity);

  // send all staged fields to the ThingSpeak channel in a single HTTP POST
  int response = ThingSpeak.writeFields(myChannelNumber, myWriteAPIKey);

  // HTTP 200 means the update was accepted successfully
  if (response == 200) Serial.println("Channel update successful.");
  else
    {
      // any other code indicates a failure (such as, 404 = bad channel)
      Serial.print("Problem updating channel. HTTP error code: ");
      Serial.println(response);
    }
}

void loop()
{
  wifi_connection();    // ensure WiFi is still connected before each cycle
  temperature_reading();    // read temperature and humidity from DHT22
  light_readings();   // read ambient light level from BH1750
  send_to_thingspeak();   // upload all readings to ThingSpeak

  delay(30000);   // wait 30 seconds before the next reading cycle
}