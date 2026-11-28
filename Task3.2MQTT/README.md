# Task 3.2 — Wave and Pat: Gesture-Controlled Lights over MQTT

This project implements a gesture-controlled lighting system using an Arduino Nano 33 IoT, an ultrasonic distance sensor and the MQTT protocol. When a hand is **waved** in front of the ultrasonic sensor, a message is published to the `ES/Prachi/Wave` topic and the bathroom and hallway lights turn ON. When a hand **pats** the sensor (comes very close and then moves away), a message is published to the `ES/Prachi/Pat` topic and both lights turn OFF.

The device both publishes and subscribes to the topics, so the lights respond to any message on them, including messages sent from other devices on the same broker.

## Hardware Required
- Arduino Nano 33 IoT Device
- Micro-USB to USB-A cable
- HC-SR04 ultrasonic distance sensor
- 2 LEDs (bathroom light and hallway light)
- Breadboard and jumper wires
- Resistors (for the LEDs and, if the sensor runs on 5 V, a voltage divider on the ECHO pin to bring it down to 3.3 V)
- 2.4 GHz WiFi network

## Software Required (Dependencies/Libraries)
- Arduino IDE 2
- WiFiNINA library (WiFi connection on the Nano 33 IoT)
- PubSubClient library (MQTT client)
- Public MQTT broker: `broker.emqx.io` (port 1883)

## Setup
1. Install the WiFiNINA and PubSubClient libraries from the Arduino IDE Library Manager.
2. Copy `arduino_secrets.h.example` to `arduino_secrets.h` and enter your WiFi name and password.
3. Upload the sketch to the Nano 33 IoT and open the Serial Monitor at 9600 baud.
4. Wait for `System Ready`, then wave or pat your hand in front of the sensor.

## Code Structure & Function Descriptions

The code initially defines the pin numbers for the ultrasonic sensor and the two LEDs, the MQTT broker and topic settings, and the constants used for gesture detection (the pat and wave distances, the sampling interval, the minimum and maximum gesture durations and the cooldown time). Global variables keep track of the gesture state, such as whether a hand is currently present, the closest distance recorded and when the hand first appeared.

In setup(), the serial connection is started, the sensor and LED pins are configured, and both lights start OFF. The device then connects to WiFi, sets the MQTT broker, registers the callback function for incoming messages, connects to the broker and subscribes to both topics.

In loop(), the code makes sure WiFi and the MQTT broker are still connected (reconnecting if either drops), calls mqtt.loop() to process incoming messages, and takes a distance reading every 50 ms using millis() rather than delay(), so the loop never blocks.

- **setLights(bool on):** turns both LEDs ON or OFF at the same time, depending on the input.
- **readDistanceCm():** sends a 10 microsecond pulse to the TRIG pin, measures how long the ECHO pin stays HIGH and converts that time into a distance in cm. It returns -1 if no echo is received.
- **detectGesture():** takes a reading and decides whether a hand is present (between 0 and 30 cm). It records when the hand appears and the closest distance it reaches. Once the hand has left the view (two missed readings in a row), the gesture is accepted only if it lasted between 100 ms and 2 seconds and the 1.5 second cooldown has passed. If the closest distance was within 10 cm it is a **pat**, otherwise it is a **wave**, and the matching message is published.
- **connectWiFi():** connects to the WiFi network and keeps retrying every 3 seconds until connected.
- **wifiStatusName():** converts a WiFi status code into readable text for the Serial Monitor.
- **connectMQTT():** connects to the broker using a random client ID (so it does not clash with other clients on the public broker) and subscribes to both topics.
- **onMessage():** runs whenever a message arrives on a subscribed topic. A message on the Wave topic turns the lights ON, and a message on the Pat topic turns the lights OFF.

Gesture detection, network handling, MQTT callbacks and light control are each kept in their own function, hence, making the code modular.

## Gesture Summary

| Gesture | How it is detected | MQTT topic | Result |
|---|---|---|---|
| Wave | Hand stays between 10 cm and 30 cm of the sensor | `ES/Prachi/Wave` | Lights ON |
| Pat | Hand comes within 10 cm of the sensor, then moves away | `ES/Prachi/Pat` | Lights OFF |