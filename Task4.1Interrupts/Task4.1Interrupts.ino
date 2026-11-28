#include <Wire.h>       // I2C communication library (used by BH1750)
#include <BH1750.h>     // library for BH1750 ambient light sensor

// define the pins for the PIR sensor, pushbutton and LEDs (configuration)
const int PIR_PIN = 2;        // PIR motion sensor output is connected to digital pin 2
const int SWITCH_PIN = 3;     // push button between D3 and GND (internal pull-up)
const int LED_HALLWAY = 4;    // hallway LED is connected to digital pin 4
const int LED_PORCH = 5;      // porch LED is connected to digital pin 5

// light and timing settings (configuration)
const float DARK_LUX = 15.0;              // below this it is considered dark
const unsigned long AUTO_OFF_MS = 30000;  // lights off 30s after last motion
const unsigned long DEBOUNCE_MS = 200;    // minimum time between ISR triggers

BH1750 lightMeter; // creates BH1750 light sensor object (default I2C address 0x23)

// global variables shared with the ISRs
// (volatile tells the compiler these can change at any time, outside the normal program flow)
volatile bool motionDetected = false;       // set to true by the motion ISR
volatile bool switchToggled = false;        // set to true by the button ISR
volatile unsigned long lastMotionIsr = 0;   // time (ms) of the last accepted motion trigger
volatile unsigned long lastSwitchIsr = 0;   // time (ms) of the last accepted button trigger

// global variables used only in loop()
bool autoOn = false;                 // true if the lights were turned on by motion
unsigned long lastActivityTime = 0;  // time of the last motion that kept the lights on

// a function to turn both LEDs ON or OFF (takes true for ON, false for OFF)
void setLights(bool on)
{
    digitalWrite(LED_PORCH, on ? HIGH : LOW);     // porch LED follows the input
    digitalWrite(LED_HALLWAY, on ? HIGH : LOW);   // hallway LED follows the input
}

// returns true if the lights are currently ON (the porch LED is used as the reference for both)
bool lightsAreOn()
{
    return digitalRead(LED_PORCH) == HIGH;
}

// ISRs: kept short, they only set a flag after a debounce check

// runs when the PIR sensor output goes HIGH (motion detected)
void onMotion()
{
    unsigned long now = millis();
    // ignore triggers that arrive too soon after the last one
    if (now - lastMotionIsr >= DEBOUNCE_MS)
    {
        lastMotionIsr = now;     // record when this trigger happened
        motionDetected = true;   // tell loop() that motion occurred
    }
}

// runs when the button is pressed (pin goes from HIGH to LOW)
void onSwitch()
{
    unsigned long now = millis();
    // ignore triggers that arrive too soon after the last one (button bounce)
    if (now - lastSwitchIsr >= DEBOUNCE_MS)
    {
        lastSwitchIsr = now;     // record when this press happened
        switchToggled = true;    // tell loop() that the button was pressed
    }
}

void setup()
{
    Serial.begin(9600);   // start serial communication for debugging
    while (!Serial && millis() < 3000)
    {
        // wait up to 3 seconds for the Serial Monitor to connect
    }

    // set both LED pins as OUTPUT and start with the lights OFF
    pinMode(LED_PORCH, OUTPUT);
    pinMode(LED_HALLWAY, OUTPUT);
    setLights(false);

    pinMode(PIR_PIN, INPUT);              // PIR sensor drives the pin itself
    pinMode(SWITCH_PIN, INPUT_PULLUP);    // internal pull-up, so no external resistor is needed

    Wire.begin();   // initialize the I2C bus
    // initialize BH1750 and warn if it is not responding
    if (!lightMeter.begin())
    {
        Serial.println("BH1750 not found -- check wiring");
    }

    // attach the interrupts so motion and button presses are never missed
    attachInterrupt(digitalPinToInterrupt(PIR_PIN), onMotion, RISING);      // trigger when motion starts
    attachInterrupt(digitalPinToInterrupt(SWITCH_PIN), onSwitch, FALLING);  // one trigger per press

    Serial.println("System ready");
}

void loop()
{
    // 1) motion event (flag set by the motion ISR)
    if (motionDetected)
    {
        motionDetected = false;   // clear the flag so the event is handled only once

        if (!lightsAreOn())
        {
            // lights are OFF: check the ambient light level before turning them ON
            float lux = lightMeter.readLightLevel();
            Serial.print("Light level: ");
            Serial.print(lux);
            Serial.println(" lx");

            if (lux < DARK_LUX)
            {
                // it is dark: turn the lights ON and start the auto-off timer
                setLights(true);
                autoOn = true;
                lastActivityTime = millis();
                Serial.println("Motion detected -- lights ON");
            }
            else
            {
                // it is bright enough: leave the lights OFF
                Serial.println("Motion detected -- too bright; lights OFF");
            }
        }
        else if (autoOn)
        {
            // lights already on from motion: skip the lux check, restart the timer
            // (the lights themselves would change the lux reading, so it is not rechecked)
            lastActivityTime = millis();
            Serial.println("Motion detected -- auto-off timer reset");
        }
        // lights switched on manually (autoOn == false): motion is ignored
    }

    // 2) button press (manual backup, works regardless of ambient light)
    if (switchToggled)
    {
        switchToggled = false;   // clear the flag so the press is handled only once
        autoOn = false;          // manual control overrides the auto-off timer

        // flip the lights: ON becomes OFF, OFF becomes ON
        bool newState = !lightsAreOn();
        setLights(newState);
        Serial.println(newState ? "Switch toggled -- lights ON"
                                : "Switch toggled -- lights OFF");
    }

    // 3) auto-off, only for lights turned on by motion
    // turn the lights OFF once 30 s have passed since the last motion
    if (autoOn && lightsAreOn() && (millis() - lastActivityTime >= AUTO_OFF_MS))
    {
        setLights(false);
        autoOn = false;
        Serial.println("No motion for 30 s -- lights OFF (auto)");
    }
}