# Task 3.1P – Create Trigger/Notification based on Sensor Data

This project implements a terrarium sunlight monitor for Linda using an Arduino Nano 33 IoT, an MQTT broker (Mosquitto) and Node-RED.

Linda has been advised to keep her terrarium in sunlight for an average of 2 hours a day. A BH1750 digital light sensor placed next to the terrarium measures the light level in lux, and the Arduino sends the reading over WiFi to a Mosquitto broker every 10 seconds. Node-RED receives the readings and detects when sunlight starts and stops. When sunlight starts hitting the terrarium, Linda receives an email. When the sunlight stops, she receives another email showing the length of that sunlight session, the total sunlight for the day, and how much of the 2 hour goal is remaining.

## Hardware Required
- Arduino Nano 33 IoT Device
- Micro-USB to USB-A cable
- BH1750 light sensor module (GY-302, I2C: VCC, GND, SCL, SDA, ADDR)
- Breadboard and jumper wires
- A computer (Mac) on the same WiFi network, running Mosquitto and Node-RED
- A Gmail account with an app password, to send the emails

## Software Required (Dependencies/Libraries)
- Arduino IDE 2
- Arduino libraries: `WiFiNINA`, `PubSubClient` and `BH1750` (by Christopher Laws)
- Mosquitto MQTT broker
- Node-RED
- Node-RED palette node: `node-red-node-email`

## Setup

1. **Mosquitto:** Added these lines to `mosquitto.conf` so the Arduino can connect, then restart Mosquitto.
   ```
   listener 1883
   allow_anonymous true
   ```
2. **Secret File:** In the sketch folder, copy `arduino_secrets.example.h` to a new file named `arduino_secrets.h` and enter your own WiFi name, WiFi password and the IP address of the computer running Mosquitto. This file is listed in `.gitignore`, so it is not uploaded to GitHub.
3. **Arduino:** Install the `BH1750` library from the Library Manager, open the sketch in the Arduino IDE, select the Arduino Nano 33 IoT and its port, and upload it. The Serial Monitor (115200 baud) shows the WiFi and MQTT connection status and a light reading in lux every 10 seconds.
4. **Node-RED:** Import `flow.json` (Menu, Import). Open the email node and enter your Gmail address, your Gmail app password, and Linda's email address. Then click Deploy.

## Code Structure & Function Descriptions

### Arduino sketch
The code initially includes the required libraries and creates a `BH1750` sensor object, along with the WiFi details, MQTT broker address, port and topic (`linda/terrarium/light`). In `setup()`, the serial monitor is started, the I2C bus is initialised with `Wire.begin()`, the BH1750 is started in continuous high-resolution mode, the Arduino connects to WiFi, and the MQTT server is set. If the sensor is not found, an error is printed to the Serial Monitor. In `loop()`, the code continuously checks that the WiFi and MQTT connections are alive and reconnects if required. Every 10 seconds it calls `readLight()` and publishes the result to the MQTT topic.

`connectWiFi()` and `connectMQTT()` are separate functions that keep trying until the connection is made and print the status to the Serial Monitor. `readLight()` reads the light level from the BH1750 in lux using `lightMeter.readLightLevel()`. Because the sensor performs its own digital measurement and returns a calibrated value, no averaging, analog conversion or inversion of the reading is needed. If the sensor returns an invalid (negative) value, the reading is skipped and nothing is published for that cycle.

### Node-RED flow
The `mqtt in` node subscribes to `linda/terrarium/light` on the Mosquitto broker. Each reading (in lux) is passed to the `sunlight logic` function node, which uses two thresholds: sunlight starts when the reading rises to the ON threshold or above, and stops when it falls to the OFF threshold or below. The ON threshold is higher than the OFF threshold (hysteresis), which prevents repeated notifications when the light level hovers around one value. A state variable makes sure each event is notified only once, and the function keeps a running total of sunlight time that resets at the start of each new day.

Output 1 of the function node goes to the `email` node (and a debug node), which sends the notification through Gmail. Output 2 sends the running total of sunlight minutes to a second debug node.