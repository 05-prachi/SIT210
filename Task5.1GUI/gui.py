import tkinter as tk        # library for building the graphical user interface
from gpiozero import LED    # class for controlling an LED connected to a GPIO pin

# define the GPIO pins for the LEDs (configuration)
# pin numbers use the BCM numbering, and each LED is connected through a resistor to GND
ROOM_PINS = {
    "Living Room": 17,    # living room LED is connected to GPIO 17 (physical pin 11)
    "Bathroom": 27,       # bathroom LED is connected to GPIO 27 (physical pin 13)
    "Closet": 22,         # closet LED is connected to GPIO 22 (physical pin 15)
}

# create one LED object for each room, so leds["Closet"] controls GPIO 22
leds = {room: LED(pin) for room, pin in ROOM_PINS.items()}


# a function to turn all the LEDs OFF
def all_off():
    for led in leds.values():    # go through every LED object
        led.off()                # set the LED pin LOW


# a function that runs when a radio button is selected (turns ON only the chosen room's LED)
def on_select():
    all_off()                                    # turn everything OFF first so only one LED stays ON
    room = selected.get()                        # get the name of the room that was selected
    leds[room].on()                              # turn ON the LED for that room
    status.config(text=f"{room} light is ON")    # update the status label on the screen


# a function to close the program safely (runs when Exit is pressed or the window is closed)
def exit_app():
    all_off()                    # make sure no LED is left ON
    for led in leds.values():
        led.close()              # release the GPIO pins
    root.destroy()               # close the window and stop the GUI loop


# set up the main window
root = tk.Tk()                                 # create the main window
root.title("Linda's Home Lighting")            # text shown in the title bar
root.geometry("320x260")                       # window size (width x height in pixels)
root.resizable(False, False)                   # stop the window from being resized
root.protocol("WM_DELETE_WINDOW", exit_app)    # closing the window with X runs exit_app()

# heading text above the radio buttons
tk.Label(root, text="Select a light to switch ON",
         font=("Helvetica", 14, "bold")).pack(pady=(15, 10))

# variable that stores the selected room (an empty string means nothing is selected yet)
# all radio buttons share it, so only one can be selected at a time
selected = tk.StringVar(value="")

# create one radio button for each room in the dictionary
for room in ROOM_PINS:
    tk.Radiobutton(root, text=room, variable=selected, value=room,
                   font=("Helvetica", 13), command=on_select    # call on_select() when clicked
                   ).pack(anchor="w", padx=60, pady=3)          # align the buttons to the left

# text that shows which light is currently ON (changed inside on_select())
status = tk.Label(root, text="All lights are OFF", font=("Helvetica", 11))
status.pack(pady=10)

# Exit button at the bottom of the window
tk.Button(root, text="Exit", font=("Helvetica", 12), width=10,
          command=exit_app).pack(pady=5)

all_off()          # start with all the LEDs OFF
root.mainloop()    # start the GUI loop and wait for the user's input