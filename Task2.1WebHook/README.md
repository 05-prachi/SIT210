# Task 2.1P – Sending Temperature and Light Data to the Web

This project reads temperature, humidity, and ambient light level from sensors connected to an Arduino Nano 33 IoT, then uploads the data to the ThingSpeak IoT cloud platform every 30 seconds over WiFi.

## Hardware Required
- Arduino Nano 33 IoT Device
- Micro-USB to USB-A cable
- DHT22 Temperature and Humidity Sensor
- BH1750 Ambient Light Sensor
- Breadboard and Jumper Wires
- Resistors

## Software Required (Dependencies/Libraries)
- Arduino IDE 2
- DHT.h
- BH1750.h
- Wire.h
- WiFiNINA.h
- ThingSpeak.h

## Code Structure & Function Descriptions

The code is organised into various functions, making the code modular.
- setup() initialises serial communication at 115200 baud, starts the DHT22 sensor, establishes the WiFi connection, initialises the ThingSpeak client, and sets up the BH1750 light sensor.
- loop() runs continuously, calling each function in sequence and waiting 30 seconds between cycles.
- wifi_connection() checks whether the board is connected to WiFi and attempts to reconnect if not, retrying every 5 seconds until a connection is established.
- temperature_reading() reads humidity and temperature from the DHT22 and prints the values to the Serial Monitor; if the sensor returns an invalid reading, the function exits early without updating the values.
- light_sensor_setting() initialises the I2C bus and the BH1750 sensor.
- light_readings() reads the current ambient light level in lux and prints it to the Serial Monitor.
- send_to_thingspeak() packages all three readings and sends them to ThingSpeak in a single HTTP POST request, with temperature assigned to Field 1, humidity to Field 2, and light level to Field 3. A response code of 200 confirms a successful upload; any other code is printed to Serial as an error.
