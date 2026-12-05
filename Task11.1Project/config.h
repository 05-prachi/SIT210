// make sure this file is only included once per build (header guard)
#pragma once

// include the Arduino core so types like uint16_t and uint8_t are available (libraries)
#include <Arduino.h>

// options (configuration) - switch features on or off
#define NONBLOCKING_WIFI 1   // 1 = start Wi-Fi without waiting (best). If it will not compile, set 0.
#define USE_SD           0   // 1 = also log every reading to a microSD module
#define DEBUG_SERIAL     1   // 1 = print each reading to the Serial Monitor

// pins (configuration) - define which digital pin each part is connected to
#define PIN_ONEWIRE    2     // both DS18B20 probes (data), 4.7k resistor to 3.3V
#define PIN_REED       3     // reed switch to GND (door sensor)
#define PIN_LED_GREEN  4     // each LED: pin -> 220 ohm -> LED -> GND
#define PIN_LED_AMBER  5     // amber LED is connected to digital pin 5
#define PIN_LED_RED    6     // red LED is connected to digital pin 6
#define PIN_BUZZER     7     // active buzzer (through a transistor)
#define PIN_SD_CS      10    // only used when USE_SD is 1 (chip select of the microSD module)

// probe addresses (configuration) - unique 8-byte address of each DS18B20 probe
// (find them with the address finder sketch, the values below are placeholders)
#define PROBE_A_ADDR {0x28, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}  // address of probe A
#define PROBE_B_ADDR {0x28, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01}  // address of probe B

// calibration: corrected temperature = reading + offset (measure in ice water, ~0 C)
const float OFFSET_A_C = 0.0f;   // correction added to probe A readings (in C)
const float OFFSET_B_C = 0.0f;   // correction added to probe B readings (in C)

// thresholds (configuration) - temperature limits and alert rules, all in C
const float RANGE_MIN_C       = 2.0f;    // safe range 2 - 8 C
const float RANGE_MAX_C       = 8.0f;    // upper end of the safe range
const float WARN_LOW_C        = 3.0f;    // amber warning at the cold end
const float WARN_HIGH_C       = 7.0f;    // amber warning at the warm end
const float MISMATCH_LIMIT_C  = 1.0f;    // probes may differ by this much
const float TREND_MIN_RATE    = 0.2f;    // C per minute needed to count as a trend
const float TREND_HORIZON_MIN = 10.0f;   // warn if a limit will be reached within this many minutes
const float DOOR_RISE_RATE    = 0.3f;    // C per minute: door overdue AND rising faster = red

// timing (ms) (configuration) - all durations are in milliseconds (UL = unsigned long)
const unsigned long SAMPLE_INTERVAL_MS  = 5000UL;     // take a new reading every 5s
const unsigned long CONVERSION_MS       = 800UL;      // 12-bit DS18B20 conversion time
const unsigned long EXCURSION_LIMIT_MS  = 300000UL;   // out of range this long -> red (5 min)
const unsigned long DOOR_TIMEOUT_MS     = 60000UL;    // door open this long -> warning
const unsigned long HEALTH_INTERVAL_MS  = 30000UL;    // send a health message every 30s
const unsigned long WIFI_RETRY_MS       = 15000UL;    // wait 15s between Wi-Fi reconnect attempts
const unsigned long MQTT_RETRY_MS       = 15000UL;    // wait 15s between MQTT reconnect attempts
const unsigned long WATCHDOG_MS         = 8000UL;     // reset the board if it hangs for 8s

// buffers (configuration) - sizes of the reading queue and the rate window
const uint16_t QUEUE_SIZE     = 300;     // readings kept while the hub is unreachable (~25 min)
const uint8_t  RATE_WINDOW    = 12;      // readings used for the rate of change (~1 min)
const uint8_t  FLUSH_PER_LOOP = 3;       // queued readings sent per pass of loop()

// MQTT (configuration) - client name and the topics this node uses
#define MQTT_CLIENT_ID   "coldguard-node1"            // unique name of this node on the broker
#define TOPIC_TELEMETRY  "coldguard/node1/telemetry"  // publishes the temperature readings
#define TOPIC_EVENT      "coldguard/node1/event"      // publishes events such as door open or alerts
#define TOPIC_HEALTH     "coldguard/node1/health"     // publishes the health status of the node
#define TOPIC_TIME       "coldguard/time"             // receives the current time from the hub
