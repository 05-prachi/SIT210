# Task 5.2 — Change the Light Intensity Using a GUI

This project extends the Tkinter lighting controller from Task 5.1P so that the brightness of the living room light in Linda's smart assisted-living home can be changed using a slider. The window shows a radio button for each room (Living Room, Bathroom and Closet), an intensity slider for the living room, a status message and an Exit button. When a room is selected, its LED turns ON and the other LEDs turn OFF. While the living room is selected, moving the slider changes the brightness of its LED in real time, anywhere from 0% to 100%, using pulse width modulation (PWM). The bathroom and closet lights are simple ON/OFF outputs.

## Hardware Required
- Raspberry Pi with Raspberry Pi OS installed
- Power supply for the Raspberry Pi
- Monitor, Keyboard and Mouse
- 3 LEDs (living room, bathroom and closet)
- 3 resistors (220 ohm, one for each LED)
- Breadboard and Jumper Wires

## Software Required (Dependencies/Libraries)
- Raspberry Pi OS
- Python 3
- Tkinter (GUI library, included with Python on Raspberry Pi OS)
- gpiozero (GPIO library, included with Raspberry Pi OS)

## Setup
1. Connect the LEDs and resistors to the Raspberry Pi as shown in the table above.
2. Save the program as `gui.py` on the Raspberry Pi.
3. Run the program from the terminal (or from Thonny):
   ```bash
   python3 gui.py
   ```
4. Select a room using the radio buttons and the matching LED will turn ON.
5. Select Living Room and move the slider to change its brightness.
6. Press **Exit** (or close the window) to turn all the LEDs OFF and close the program.

## How PWM Works

A GPIO pin is a digital output, so it is either HIGH (3.3 V) or LOW (0 V) and cannot output an intermediate voltage directly. PWM switches the pin ON and OFF very quickly, and the fraction of each cycle for which the signal is HIGH is called the duty cycle. The LED only receives power during the ON part of each cycle, and since the switching is too fast for the eye to see, the LED appears steadily lit at a brightness roughly proportional to the duty cycle (100% is fully bright, 50% is about half as bright and 0% is OFF).

In this program the slider value (0 to 100) is divided by 100 and assigned to the value property of a PWMLED object from gpiozero, which generates the PWM signal with that duty cycle.

## Code Structure & Function Descriptions

The code initially imports Tkinter for the GUI and the LED and PWMLED classes from gpiozero. A dictionary called leds holds one object for each room: a PWMLED on GPIO 18 for the living room, and standard LED objects on GPIO 27 (bathroom) and GPIO 22 (closet).

In the GUI layout section, the main window is created with a fixed size, a heading label and a StringVar called selected. All the radio buttons share this variable, so only one can be selected at a time, and it starts empty so all the LEDs begin OFF. The radio buttons are created in a loop over the leds dictionary, and each one calls on_select() when it is clicked. A horizontal Scale widget from 0 to 100 is added for the living room intensity. It starts at 100 and disabled, and it calls on_slide() every time it moves. A status label shows which light is ON, and the Exit button calls exit_app(). Closing the window with the X button is also linked to exit_app(), so the LEDs are always switched OFF and the GPIO pins released, however the program is closed.

- **all_off():** loops through every LED object and turns it OFF.
- **apply_living_room():** reads the slider value, divides it by 100 and sets it as the PWM duty cycle of the living room LED, then updates the status label.
- **on_select():** runs when a radio button is clicked. It calls all_off() first so that only one LED stays ON. If the living room is selected, it enables the slider and applies the last slider level. Otherwise, it disables the slider and turns ON the chosen room's LED.
- **on_slide():** runs every time the slider moves, and updates the brightness only while the living room is selected.
- **exit_app():** turns all the LEDs OFF, releases the GPIO pins using close() and closes the window.

Finally, all_off() is called so everything starts OFF, and mainloop() starts the GUI and waits for the user's input. There is no polling, as all the behaviour happens in callbacks in response to the user.

The slider position is remembered, so returning to the living room restores the last chosen brightness.