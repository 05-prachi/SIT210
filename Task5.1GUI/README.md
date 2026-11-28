# Task 5.1P — Making a Graphical User Interface

This project implements a graphical user interface (GUI) for controlling the lights in Linda's smart assisted-living home using a Raspberry Pi. The window shows a radio button for each room (Living Room, Bathroom and Closet). When a room is selected, its LED turns ON and the other LEDs turn OFF, so only one light is ON at a time. A status message shows which light is currently ON, and an Exit button turns all the lights OFF and closes the program.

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
2. Save the program as `lights_gui.py` on the Raspberry Pi.
3. Run the program from the terminal (or from Thonny):
   ```bash
   python3 lights_gui.py
   ```
4. Select a room using the radio buttons and the matching LED will turn ON.
5. Press **Exit** (or close the window) to turn all the LEDs OFF and close the program.

## Code Structure & Function Descriptions

The code initially imports Tkinter for the GUI and the LED class from gpiozero. A dictionary called ROOM_PINS stores the GPIO pin number for each room, and a second dictionary called leds creates one LED object for each room from it. This means a new room can be added by adding a single entry to ROOM_PINS.

In the GUI layout section, the main window is created with a fixed size, a heading label and a StringVar called selected. All the radio buttons share this variable, so only one can be selected at a time, and it starts empty so all the LEDs begin OFF. The radio buttons are created in a loop over ROOM_PINS, and each one calls on_select() when it is clicked. A status label shows which light is ON, and the Exit button calls exit_app(). Closing the window with the X button is also linked to exit_app(), so the LEDs are always switched OFF and the GPIO pins released, however the program is closed.

- **all_off():** loops through every LED object and turns it OFF.
- **on_select():** runs when a radio button is clicked. It calls all_off() first so that only one LED stays ON, reads the selected room from the shared variable, turns that room's LED ON and updates the status label.
- **exit_app():** turns all the LEDs OFF, releases the GPIO pins using close() and closes the window.

Finally, all_off() is called so everything starts OFF, and mainloop() starts the GUI and waits for the user's input.

all_off(), on_select() and exit_app() are reusable functions that work for every room through the leds dictionary rather than writing separate code for each LED, hence, making the code modular.