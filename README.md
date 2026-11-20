# Task 1.1P — Switching ON Lights: Modular Programming Approach

This project implements a timed, button-triggered lighting system for Linda's smart assisted-living home using an Arduino Nano 33 IoT.

When Linda arrives home in the dark and presses the push button at her door, the porch light and the the lights in the entryway of the house turn ON simultaneously. These lights turn OFF sequentially, that is, the porch light turns OFF 30 seconds after the button is pressed, and the hallway light turns OFF after another 30 seconds, meaning it stays ON for 60 seconds in total.

## Hardware Required
- Arduino Nano 33 IoT Device
- Micro-USB to USB-A cable
- A mobile phone with Arduino Cloud
- WiFi enabled device like a Laptop
- LEDs
- Push button
- Breadboard and jumper wires
- Resistors

## Software Required (Dependencies/Libraries)
- Arduino IDE 2

## Code Structure & Function Descriptions

The code initially defines the pin numbers for the porch light, hallway light, and push button. In setup(), the button pin is configured as INPUT_PULLUP so no external resistor is needed, and both LED pins are set as outputs. In loop(), the code continuously checks if the button is pressed. When pressed, it calls turnOnLight() twice, once for each LED, turning both on at the same time. It then calls turnOffLight() for the porch light with a 30 second delay, which waits 30 seconds and turns it off. It then calls turnOffLight() again for the hallway light with another 30 second delay, turning it off after 60 seconds total.
turnOnLight() and turnOffLight() are reusable functions that accept parameters, meaning the same functions handle both lights rather than writing separate functions for each, hence, making the code modular.
