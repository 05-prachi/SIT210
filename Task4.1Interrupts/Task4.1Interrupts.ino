#include <Wire.h>
#include <BH1750.h>

const int PIR_PIN = 2;    // interrupt-capable
const int SWITCH_PIN = 3; // interrupt-capable
const int PORCH_LED = 5;
const int HALL_LED = 4;

const float DARK_THRESHOLD_LUX = 30.0;          // lights only turn on automatically below this
const unsigned long DEBOUNCE_MS = 200;          // minimum time between accepted interrupts
const unsigned long LIGHT_TIMEOUT_MS = 30000;   // auto-off after this long with no motion
const unsigned long PIR_WARMUP_MS = 30000;      // PIR readings are ignored for this long after power-up

BH1750 lightMeter; // default I2C address 0x23 (ADDR pin low / unconnected)

volatile bool motionDetected = false;
volatile bool switchToggled = false;
volatile unsigned long lastMotionTime = 0;
volatile unsigned long lastSwitchTime = 0;

bool lightsOn = false;
bool autoOn = false;                // true only if the lights were switched on by motion
bool pirReady = false;              // becomes true once the warm-up period has passed
unsigned long lastActivityTime = 0; // last time motion kept the lights on

void setLights(bool on)
{
    lightsOn = on;
    digitalWrite(PORCH_LED, on ? HIGH : LOW);
    digitalWrite(HALL_LED, on ? HIGH : LOW);
}

void onMotion()
{
    unsigned long now = millis();
    if (now - lastMotionTime >= DEBOUNCE_MS)
    {
        lastMotionTime = now;
        motionDetected = true;
    }
}

void onSwitch()
{
    unsigned long now = millis();
    if (now - lastSwitchTime >= DEBOUNCE_MS)
    {
        lastSwitchTime = now;
        switchToggled = true;
    }
}

void setup()
{
    Serial.begin(9600);
    while (!Serial && millis() < 3000)
    {
    } // wait briefly for Serial Monitor

    pinMode(PORCH_LED, OUTPUT);
    pinMode(HALL_LED, OUTPUT);
    setLights(false);

    pinMode(PIR_PIN, INPUT);
    pinMode(SWITCH_PIN, INPUT_PULLUP);

    Wire.begin();
    if (!lightMeter.begin()) Serial.println("BH1750 Not Found - Check Wiring");

    attachInterrupt(digitalPinToInterrupt(PIR_PIN), onMotion, RISING);
    attachInterrupt(digitalPinToInterrupt(SWITCH_PIN), onSwitch, CHANGE);

    Serial.println("System Ready -- PIR warming up (30s), manual switch works now");
}

void loop()
{
    // PIR warm-up: non-blocking, so the manual switch still works meanwhile
    if (!pirReady)
    {
        if (millis() >= PIR_WARMUP_MS)
        {
            pirReady = true;
            motionDetected = false; // discard any false triggers from warm-up
            Serial.println("PIR Ready");
        }
        else motionDetected = false; // ignore motion until the sensor has settled
    }

    if (motionDetected)
    {
        motionDetected = false;

        if (lightsOn && autoOn)
        {
            // lights already on from motion, so skip the darkness check and just restart the timeout
            lastActivityTime = millis();
            Serial.println("Motion Detected -- Auto-off Timer Reset");
        }
        else if (lightsOn) Serial.println("Motion Detected -- Lights already ON (manual)");
        else
        {
            float lux = lightMeter.readLightLevel(); // I2C read is done here, not in the ISR
            Serial.print("Light level: ");
            Serial.print(lux);
            Serial.println(" lux");

            if (lux < DARK_THRESHOLD_LUX)
            {
                setLights(true);
                autoOn = true;
                lastActivityTime = millis();
                Serial.println("Motion Detected -- Lights ON");
            }
            else Serial.println("Motion Detected -- Too bright; Lights OFF");
        }
    }

    if (switchToggled)
    {
        switchToggled = false;

        autoOn = false;      // manual control overrides the auto-off timer
        setLights(!lightsOn); // manual backup works regardless of light level
        Serial.println(lightsOn ? "Switch Toggled -- Lights ON"
                                : "Switch Toggled -- Lights OFF");
    }

    // auto-off: only for lights turned on by motion (millis() subtraction is rollover-safe)
    if (lightsOn && autoOn && millis() - lastActivityTime >= LIGHT_TIMEOUT_MS)
    {
        setLights(false);
        autoOn = false;
        Serial.println("No Motion for 30s -- Lights OFF (auto)");
    }
}