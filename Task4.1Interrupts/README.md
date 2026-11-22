# Task 4.1P – Handling Interrupts

This project implements an interrupt-driven porch and hallway lighting system for Linda using an Arduino Nano 33 IoT, a PIR motion sensor, a BH1750 light sensor and a push button.

Linda often returns home late from Bingo nights and finds it hard to locate a light switch in the dark. When the PIR sensor detects her at the door and the BH1750 reports that it is dark, the porch and hallway LEDs switch on automatically and switch off again after 30 seconds without motion. The push button is kept as a manual backup in case motion is not detected, and it works regardless of the light level. Both inputs are handled with hardware interrupts rather than polling.

## Hardware Required
- Arduino Nano 33 IoT
- Micro-USB to USB-A cable
- PIR motion sensor
- BH1750 ambient light sensor module
- Push button (the task sheet specifies a slider switch; a push button was used in this build)
- 2 LEDs (porch and hallway)
- 2 x 220 Ω resistors
- Breadboard and jumper wires

## Software Required (Dependencies/Libraries)
- Arduino IDE 2
- Arduino library: `BH1750` (by Christopher Laws, install from the Library Manager)
- `Wire` library (built in)

## Setup

1. **Wiring:** Connect the components as shown in the circuit diagram in the report.
2. **Library:** In the Arduino IDE, open Library Manager and install the `BH1750` library.
3. **Upload:** Open `Task4.1Interrupts.ino`, select the Arduino Nano 33 IoT and its port, and upload the sketch.
4. **Test:** Open the Serial Monitor at 9600 baud. It should print `System Ready -- PIR warming up (30s), manual switch works now`, and then `PIR Ready` after 30 seconds.
   - Once `PIR Ready` appears, cover the BH1750 (so the reading is below 30 lux) and wave in front of the PIR: the LEDs turn on and the lux value and a message are printed.
   - Stay still for 30 seconds: the LEDs turn off automatically.
   - Press the push button: the LEDs turn on or off regardless of the light level, and manual lights stay on until the button is pressed again.

**Note:** PIR sensors can produce false triggers for the first 30 to 60 seconds after power-up. The sketch ignores PIR motion for the first 30 seconds (the warm-up period), but if you still see false triggers after `PIR Ready` appears, wait a little longer before testing or increase `PIR_WARMUP_MS`.

## Code Structure & Function Descriptions

### Constants and variables
The sketch first defines the pins, the darkness threshold (`DARK_THRESHOLD_LUX`, 30 lux), the debounce time (`DEBOUNCE_MS`, 200 ms), the auto-off delay (`LIGHT_TIMEOUT_MS`, 30 seconds) and the PIR warm-up time (`PIR_WARMUP_MS`, 30 seconds). Two `volatile bool` flags (`motionDetected`, `switchToggled`) and two `volatile` timestamps are shared between the interrupt service routines (ISRs) and `loop()`. The variables `lightsOn`, `autoOn`, `pirReady` and `lastActivityTime` are only used in `loop()`. `autoOn` records whether the lights were switched on by motion, so that the auto-off applies only to those lights. `pirReady` becomes `true` once the warm-up period has passed.

### Interrupt service routines
`onMotion()` runs on a `RISING` edge from the PIR sensor and `onSwitch()` runs on a `FALLING` edge from the push button (the pin is pulled LOW once per press). Each one checks that at least 200 ms have passed since its previous call (debounce) and then sets its flag. The ISRs are kept very short and contain no I2C or Serial calls.

### `setup()`
Starts the Serial Monitor (9600 baud), configures the LED pins as outputs and switches the lights off, sets the PIR pin as an input and the button pin as `INPUT_PULLUP`, starts I2C and the BH1750, and attaches the two hardware interrupts with `attachInterrupt()`. It then prints a message saying the PIR is warming up. The warm-up itself is handled in `loop()`, so `setup()` does not block.

### `loop()`
`loop()` does not read the PIR or button pins. It only reacts to the flags set by the ISRs:
- **PIR warm-up:** Until `PIR_WARMUP_MS` has passed since power-up, any motion flag is discarded. This is done with `millis()` rather than `delay()`, so the push button still works during the warm-up. When the period ends, `pirReady` is set, any leftover motion flag is cleared and `PIR Ready` is printed.
- **Motion flag set:** If the lights are off, it reads the BH1750 (the I2C read is done here, not in the ISR). If the reading is below the darkness threshold, both LEDs are switched on and the auto-off timer starts. If the lights are already on from motion, the darkness check is skipped (the LEDs themselves would raise the lux reading) and the auto-off timer is restarted. If the lights are on from the manual button, the motion is ignored.
- **Button flag set:** `autoOn` is cleared so manual control overrides the timer, and the state of both LEDs is toggled regardless of the light level.
- **Auto-off check:** If the lights were switched on by motion and 30 seconds have passed since the last motion, both LEDs are switched off. The elapsed time uses `millis()` subtraction, which stays correct when the counter rolls over.

### `setLights(bool on)`
Updates the `lightsOn` state and sets both LED pins together.