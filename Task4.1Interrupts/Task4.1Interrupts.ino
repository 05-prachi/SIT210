#include <Wire.h>
#include <BH1750.h>

const int PIR_PIN = 2;
const int SWITCH_PIN = 3; // push button between D3 and GND (internal pull-up)
const int LED_HALLWAY = 4;
const int LED_PORCH = 5;

const float DARK_LUX = 15.0;             // below this it is considered dark
const unsigned long AUTO_OFF_MS = 30000; // lights off 30s after last motion
const unsigned long DEBOUNCE_MS = 200;   // minimum time between ISR triggers

BH1750 lightMeter; // default I2C address 0x23

// Shared with the ISRs
volatile bool motionDetected = false;
volatile bool switchToggled = false;
volatile unsigned long lastMotionIsr = 0;
volatile unsigned long lastSwitchIsr = 0;

// Used only in loop()
bool autoOn = false;                // true if the lights were turned on by motion
unsigned long lastActivityTime = 0; // time of the last motion that kept the lights on

void setLights(bool on)
{
    digitalWrite(LED_PORCH, on ? HIGH : LOW);
    digitalWrite(LED_HALLWAY, on ? HIGH : LOW);
}

bool lightsAreOn()
{
    return digitalRead(LED_PORCH) == HIGH;
}

// ISRs: kept short, they only set a flag after a debounce check
void onMotion()
{
    unsigned long now = millis();
    if (now - lastMotionIsr >= DEBOUNCE_MS)
    {
        lastMotionIsr = now;
        motionDetected = true;
    }
}

void onSwitch()
{
    unsigned long now = millis();
    if (now - lastSwitchIsr >= DEBOUNCE_MS)
    {
        lastSwitchIsr = now;
        switchToggled = true;
    }
}

void setup()
{
    Serial.begin(9600);
    while (!Serial && millis() < 3000)
    {
    }

    pinMode(LED_PORCH, OUTPUT);
    pinMode(LED_HALLWAY, OUTPUT);
    setLights(false);

    pinMode(PIR_PIN, INPUT);
    pinMode(SWITCH_PIN, INPUT_PULLUP);

    Wire.begin();
    if (!lightMeter.begin())
    {
        Serial.println("BH1750 not found -- check wiring");
    }

    attachInterrupt(digitalPinToInterrupt(PIR_PIN), onMotion, RISING);
    attachInterrupt(digitalPinToInterrupt(SWITCH_PIN), onSwitch, FALLING); // one trigger per press

    Serial.println("System ready");
}

void loop()
{
    // motion event
    if (motionDetected)
    {
        motionDetected = false;

        if (!lightsAreOn())
        {
            float lux = lightMeter.readLightLevel();
            Serial.print("Light level: ");
            Serial.print(lux);
            Serial.println(" lx");

            if (lux < DARK_LUX)
            {
                setLights(true);
                autoOn = true;
                lastActivityTime = millis();
                Serial.println("Motion detected -- lights ON");
            }
            else
            {
                Serial.println("Motion detected -- too bright; lights OFF");
            }
        }
        else if (autoOn)
        {
            // Lights already on from motion: skip the lux check, restart the timer
            lastActivityTime = millis();
            Serial.println("Motion detected -- auto-off timer reset");
        }
        // Lights switched on manually (autoOn == false): motion is ignored
    }

    // 2) Button press (manual backup, works regardless of ambient light)
    if (switchToggled)
    {
        switchToggled = false;
        autoOn = false; // manual control overrides the auto-off timer

        bool newState = !lightsAreOn();
        setLights(newState);
        Serial.println(newState ? "Switch toggled -- lights ON"
                                : "Switch toggled -- lights OFF");
    }

    // 3) Auto-off, only for lights turned on by motion
    if (autoOn && lightsAreOn() && (millis() - lastActivityTime >= AUTO_OFF_MS))
    {
        setLights(false);
        autoOn = false;
        Serial.println("No motion for 30 s -- lights OFF (auto)");
    }
}