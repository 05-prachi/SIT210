import tkinter as tk                 # library for building the graphical user interface
from gpiozero import LED, PWMLED     # classes for controlling an ON/OFF LED and a dimmable (PWM) LED

# define the LEDs for each room (configuration)
# pin numbers use the BCM numbering, and each LED is connected through a 220 ohm resistor to GND
leds = {
    "Living Room": PWMLED(18),    # living room LED is connected to GPIO 18 (physical pin 12), PWM-capable
    "Bathroom": LED(27),          # bathroom LED is connected to GPIO 27 (physical pin 13)
    "Closet": LED(22),            # closet LED is connected to GPIO 22 (physical pin 15)
}


# a function to turn all the LEDs OFF
def all_off():
    for led in leds.values():    # go through every LED object
        led.off()                # set the LED pin LOW (0% duty cycle for the PWM LED)


# a function to set the living room brightness from the slider (0-100 is converted to 0.0-1.0)
def apply_living_room():
    level = slider.get()                      # read the current slider value (0-100)
    leds["Living Room"].value = level / 100   # set the PWM duty cycle (e.g. 50 becomes 0.5)
    status.config(text=f"Living Room light is ON at {level}%")   # update the status label on the screen


# a function that runs when a radio button is selected
def on_select():
    all_off()                    # turn everything OFF first so only one LED stays ON
    room = selected.get()        # get the name of the room that was selected

    if room == "Living Room":
        slider.config(state=tk.NORMAL)    # enable the slider, only the living room can be dimmed
        apply_living_room()               # turn ON the living room LED at the last slider level
    else:
        slider.config(state=tk.DISABLED)  # disable the slider, the other rooms are only ON or OFF
        leds[room].on()                   # turn ON the LED for the chosen room
        status.config(text=f"{room} light is ON")   # update the status label on the screen


# a function that runs every time the slider moves (takes the new slider value as input)
def on_slide(value):
    # only change the brightness while the living room is selected
    if selected.get() == "Living Room":
        apply_living_room()


# a function to close the program safely (runs when Exit is pressed or the window is closed)
def exit_app():
    all_off()                    # make sure no LED is left ON
    for led in leds.values():
        led.close()              # release the GPIO pins
    root.destroy()               # close the window and stop the GUI loop


# set up the main window
root = tk.Tk()                                 # create the main window
root.title("Linda's Home Lighting")            # text shown in the title bar
root.geometry("360x340")                       # window size (width x height in pixels)
root.resizable(False, False)                   # stop the window from being resized
root.protocol("WM_DELETE_WINDOW", exit_app)    # closing the window with X runs exit_app()

# heading text above the radio buttons
tk.Label(root, text="Select a light to switch ON",
         font=("Helvetica", 14, "bold")).pack(pady=(15, 10))

# variable that stores the selected room (an empty string means nothing is selected yet)
# all radio buttons share it, so only one can be selected at a time
selected = tk.StringVar(value="")

# create one radio button for each room in the dictionary
for room in leds:
    tk.Radiobutton(root, text=room, variable=selected, value=room,
                   font=("Helvetica", 13), command=on_select    # call on_select() when clicked
                   ).pack(anchor="w", padx=60, pady=3)          # align the buttons to the left

# slider for the living room intensity (0 to 100 percent)
slider = tk.Scale(root, from_=0, to=100, orient=tk.HORIZONTAL, length=240,
                  label="Living Room intensity (%)", font=("Helvetica", 11),
                  command=on_slide)      # call on_slide() every time the slider moves
slider.set(100)                          # start at full brightness (remembered when returning to the living room)
slider.config(state=tk.DISABLED)         # disabled until the living room is selected
slider.pack(pady=10)

# text that shows which light is currently ON (changed inside on_select() and apply_living_room())
status = tk.Label(root, text="All lights are OFF", font=("Helvetica", 11))
status.pack(pady=5)

# Exit button at the bottom of the window
tk.Button(root, text="Exit", font=("Helvetica", 12), width=10,
          command=exit_app).pack(pady=5)

all_off()          # start with all the LEDs OFF
root.mainloop()    # start the GUI loop and wait for the user's input