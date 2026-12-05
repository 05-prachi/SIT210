# Task 11.1 — ColdGuard: A Low-Cost, Fault-Tolerant Cold Chain Monitor for Vaccine and Medicine Transport

ColdGuard is an embedded cold chain monitor for small pharmacies and rural clinics that receive vaccine and medicine deliveries by van. Vaccines must be kept between 2 °C and 8 °C, and a failing cooling unit, a door left open or a hot day can spoil a batch without the driver noticing. ColdGuard has two devices. A **cargo node** (Arduino Nano 33 IoT) measures the temperature with two redundant probes, detects whether the cargo door is open, decides the status locally and shows it on three LEDs and a buzzer. A **cab hub** (Raspberry Pi) runs the Mosquitto MQTT broker, stores every reading and uses **Node-RED** to send an email notification when something goes wrong. The Pi also acts as the Wi-Fi access point, so the whole system works without an internet connection, and only the email notification needs one.

## Hardware Required

**Cargo node**
- Arduino Nano 33 IoT
- 2 × DS18B20 waterproof temperature probes
- 4.7 kΩ resistor (1-Wire pull-up)
- Reed switch and magnet (cargo door sensor)
- 3 LEDs: green, amber and red
- 3 resistors (220 Ω, one for each LED)
- Active buzzer
- Optional microSD module and card
- Breadboard, jumper wires, USB cable, vehicle USB supply

**Cab hub**
- Raspberry Pi 4 with microSD card, power supply and a display

## Software Required (Dependencies/Libraries)

**Cargo node (Arduino IDE 2)**
- WiFiNINA library (Wi-Fi on the Nano 33 IoT)
- PubSubClient library (MQTT client)
- OneWire and DallasTemperature libraries (DS18B20 probes)

**Cab hub (Raspberry Pi)**
- Raspberry Pi OS
- Mosquitto MQTT broker (and Wi-Fi access point)
- Node-RED with the `node-red-node-email` node (email notifications)
- Python 3 (subscriber, SQLite database and GUI)

## Setup

**1. Hub (Raspberry Pi)**
1. Install Mosquitto and set up the Pi as a Wi-Fi access point.
2. Install Node-RED and the email node, then import the ColdGuard flow (see Email Notifications below).
3. Start the Python subscriber and GUI.

**2. Cargo node (Arduino Nano 33 IoT)**
1. Install the WiFiNINA, PubSubClient, OneWire and DallasTemperature libraries from the Library Manager.
2. Copy `arduino_secrets.h.example` to `arduino_secrets.h` and enter the Pi's Wi-Fi name, password and broker IP address.
3. Adjust any thresholds or pins in `config.h`.
4. Upload the sketch and open the Serial Monitor to check the connection.

**3. In the vehicle**
1. Power the Pi first, then the cargo node.
2. Place the probes among the cargo and fix the magnet and reed switch on the door and frame.

## How It Works

Every 5 seconds the node reads both probes and the door switch, checks the probes against each other, calculates the average temperature and its rate of change, and classifies the status.

| Status | LED | Meaning |
|---|---|---|
| Green | Green LED ON | Both probes valid, in range, stable and the door is closed |
| Amber (warning) | Amber LED ON | Temperature has crossed a warning threshold (7 °C or 3 °C), is trending toward a limit, the door has been open too long, or the probes disagree by more than 1 °C |
| Red | Red LED ON and buzzer | Temperature stays outside 2–8 °C for longer than the set time, or a sensor fault occurs |

Every reading is stored locally first and then published. If the hub is unreachable, the node buffers the readings and retries every interval, then syncs the backlog (oldest first, with the original timestamps) when the link returns. The local LEDs and buzzer work even with no network.

## MQTT Topics

| Topic | Direction |
|---|---|
| `coldguard/node1/telemetry` | node → hub |
| `coldguard/node1/event` | node → hub |
| `coldguard/node1/health` | node → hub |
| `coldguard/time` | hub → node (retained) |

## Email Notifications (Node-RED)

Node-RED runs on the Pi and subscribes to the same Mosquitto broker as the Python subscriber. The flow is:

1. An **mqtt in** node subscribes to the event topic (`coldguard/node1/event`).
2. A **function** node checks the event type (excursion, sensor fault, sensor mismatch, node link lost) and builds the email subject and message.
3. An **email** node sends the message through an SMTP server.

Enter the SMTP account details in the email node inside Node-RED rather than in the code, and do not commit them to GitHub. If the Pi has no internet access, the alert stays in the log and on the GUI, and the local LEDs and buzzer still work.

## Fault Tolerance

The design principle is to fail safe: any fault must raise an alert and never silently display a normal reading.

| Failure | Response |
|---|---|
| Probe unplugged or failed (−127 °C or 85 °C readings) | Fault alert; continues on the remaining probe with a degraded-mode warning |
| Probes disagree by more than 1 °C | Sensor mismatch warning; the worse reading is used |
| Both probes invalid | Red status, buzzer, fault published and stored |
| Door left open | Amber; red if the temperature also rises |
| Wi-Fi or hub loss | Readings stored and buffered, then synced when the link returns |
| Node hang | Hardware watchdog resets the node |
| Node silent | Hub marks the node link as FAULT after three missed intervals and sends an alert |

## Default Configuration

| Setting | Default |
|---|---|
| Sampling interval | 5 s |
| Valid range | 2–8 °C |
| Warning threshold | 7 °C (and 3 °C at the cold end) |
| Excursion time limit | 5 min out of range |
| Probe mismatch limit | 1 °C |
| Door-open warning | 60 s |
| Watchdog timeout | 8 s |
| Hub node-silent limit | 3 intervals |

The exact limits should be checked against the guidance for the product being transported.
