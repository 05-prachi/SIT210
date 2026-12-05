# import the GUI toolkit, date handling and dialog helpers (imports)
import tkinter as tk
from datetime import datetime
from tkinter import filedialog, messagebox, ttk

# import matplotlib and force the Tk backend so the chart can be embedded in the window (imports)
import matplotlib
matplotlib.use("TkAgg")
import matplotlib.dates as mdates
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
from matplotlib.figure import Figure

# import the project settings and the hub that collects the sensor data (imports)
import config as cfg
from coldguard import ColdGuard

# define the status colors and the severity ranking (configuration)
COL = {"GREEN": "#2e9e4f", "AMBER": "#f0a500", "RED": "#d93025", "GREY": "#777777"}  # GREY is used when there is no data
RANK = {"GREEN": 0, "AMBER": 1, "RED": 2}  # higher number means a worse status


# the main window class (takes the Tk root and the ColdGuard hub as parametric inputs)
class Dashboard:
    def __init__(self, root, hub):
        # keep a reference to the hub and start the refresh counter at 0
        self.hub, self.tick = hub, 0

        # set the window title and size
        root.title("ColdGuard Hub")
        root.geometry("1100x780")

        # build the top bar that holds the status, the temperature and the health panel
        top = tk.Frame(root)
        top.pack(fill="x", padx=10, pady=8)

        # big status box on the left (starts as WAITING in grey)
        self.status = tk.Label(top, text="WAITING", font=("Helvetica", 40, "bold"), fg="white",
                               bg=COL["GREY"], width=11, pady=12)
        self.status.pack(side="left")

        # info block next to the status box (temperature and details)
        info = tk.Frame(top)
        info.pack(side="left", padx=18)
        self.temp = tk.Label(info, text="-- C", font=("Helvetica", 34, "bold"))  # main temperature reading
        self.temp.pack(anchor="w")
        self.detail = tk.Label(info, text="", font=("Helvetica", 12))  # probe values, door state and rate of change
        self.detail.pack(anchor="w")

        # health panel on the right, one row per component
        box = ttk.LabelFrame(top, text="Health")
        box.pack(side="right")
        self.health = {}  # maps each component name to its indicator label
        for i, name in enumerate(("Probe A", "Probe B", "Door sensor", "Node link", "SD log")):
            tk.Label(box, text=name, anchor="w", width=12).grid(row=i, column=0, padx=6, pady=1)  # component name
            lab = tk.Label(box, text="--", width=9, fg="white", bg=COL["GREY"])  # indicator light, grey until data arrives
            lab.grid(row=i, column=1, padx=6, pady=1)
            self.health[name] = lab

        # create the temperature chart and embed it in the window
        self.fig = Figure(figsize=(9, 3.2), dpi=100)
        self.ax = self.fig.add_subplot(111)
        self.canvas = FigureCanvasTkAgg(self.fig, master=root)
        self.canvas.get_tk_widget().pack(fill="both", expand=True, padx=10)

        # button bar for the export and new trip actions
        bar = tk.Frame(root)
        bar.pack(fill="x", padx=10, pady=4)
        tk.Button(bar, text="Export CSV report", command=self.export).pack(side="left")
        tk.Button(bar, text="Start new trip", command=self.new_trip).pack(side="left", padx=8)

        # alerts table at the bottom (one column per alert field)
        cols = ("time", "level", "state", "key", "message")
        self.table = ttk.Treeview(root, columns=cols, show="headings", height=8)
        for c, w in zip(cols, (140, 70, 80, 140, 660)):  # column widths in pixels
            self.table.heading(c, text=c.title())
            self.table.column(c, width=w, anchor="w")
        self.table.pack(fill="x", padx=10, pady=(0, 10))

        # run the first refresh, which then reschedules itself
        self.refresh()

    # a function to set an indicator light (takes the label, the text and the state as parametric inputs)
    @staticmethod
    def light(label, text, good):
        # good is True -> green, False -> red, None -> grey (unknown)
        label.config(text=text, bg=COL["GREEN"] if good is True else COL["RED"] if good is False else COL["GREY"])

    # a function that refreshes the dashboard once per second
    def refresh(self):
        try:
            self.update_status()  # status and health lights are updated every second
            if self.tick % 3 == 0:  # chart and table are heavier, so they are updated every 3rd second
                self.draw_chart()
                self.fill_table()
            self.tick += 1
        except Exception as exc:
            print("dashboard error:", exc)  # log the error but keep the dashboard running
        self.status.after(1000, self.refresh)  # schedule the next refresh in 1000 ms

    # a function to update the status box, the temperature and the health lights
    def update_status(self):
        s = self.hub.snapshot()  # get the current state from the hub
        L = s["latest"]  # latest reading (None if nothing has been received yet)

        if L is None:
            # no reading received yet, so show the waiting state
            self.status.config(text="WAITING", bg=COL["GREY"])
            self.temp.config(text="-- C")
            self.detail.config(text="Waiting for the cargo node")
        elif s["stale"]:  # fail safe: never show an old green
            # the reading is too old, so show NO DATA in red with the time of the last reading
            self.status.config(text="NO DATA", bg=COL["RED"])
            self.temp.config(text="-- C")
            self.detail.config(text="Node link lost. Last reading " +
                                    datetime.fromtimestamp(L["ts"]).strftime("%H:%M:%S"))
        else:
            # pick the worse of the node status and the hub status (hub can only make it worse)
            level = max(L["status"], s["hub_level"], key=lambda k: RANK[k])
            # format a probe value (shows FAULT when the probe has no reading)
            f = lambda v: "FAULT" if v is None else f"{v:.1f}"
            # format the rate of change in C/min (empty when not available)
            rate = "" if L["rate"] is None else f"   Rate: {L['rate']:+.2f} C/min"
            self.status.config(text=level, bg=COL[level])
            self.temp.config(text="-- C" if L["t"] is None else f"{L['t']:.1f} C")
            self.detail.config(text=f"A: {f(L['ta'])}   B: {f(L['tb'])}   "
                                    f"Door: {'OPEN' if L['door'] else 'closed'}{rate}")

        # update the health lights
        h = s["health"]
        # probe A: grey with no data, red on fault, green when OK
        self.light(self.health["Probe A"], "--" if not L else ("FAULT" if L["ta"] is None else "OK"),
                   None if not L else L["ta"] is not None)
        # probe B: same logic as probe A
        self.light(self.health["Probe B"], "--" if not L else ("FAULT" if L["tb"] is None else "OK"),
                   None if not L else L["tb"] is not None)
        # door sensor: OK as soon as any reading exists
        self.light(self.health["Door sensor"], "--" if not L else "OK", None if not L else True)
        # node link: status text comes straight from the hub (OK, FAULT or unknown)
        link = s["link"]
        self.light(self.health["Node link"], link, True if link == "OK" else False if link == "FAULT" else None)
        # SD log: status comes from the hub health dictionary (NA when not reported)
        sd = h.get("sd", "NA")
        self.light(self.health["SD log"], sd, True if sd == "OK" else False if sd == "FAULT" else None)

    # a function to redraw the temperature chart from the 30 most recent readings
    def draw_chart(self):
        rows = self.hub.db.recent(30)  # each row: (timestamp, probe A, probe B, used temp, door open)
        ax = self.ax
        ax.clear()

        # shade the allowed temperature range in green
        ax.axhspan(cfg.RANGE_MIN_C, cfg.RANGE_MAX_C, color=COL["GREEN"], alpha=0.15,
                   label=f"{cfg.RANGE_MIN_C:g}-{cfg.RANGE_MAX_C:g} C")

        nan = float("nan")  # NaN leaves a gap in the line where a probe has no reading
        vals = []
        if rows:
            xs = [datetime.fromtimestamp(r[0]) for r in rows]  # x axis: timestamps as datetimes
            col = lambda i: [r[i] if r[i] is not None else nan for r in rows]  # pull one column, None becomes NaN
            ax.plot(xs, col(1), lw=0.8, color="#1f77b4", label="Probe A")
            ax.plot(xs, col(2), lw=0.8, color="#9467bd", label="Probe B")
            ax.plot(xs, col(3), lw=2, color="black", label="Used")  # the temperature the hub actually uses
            vals = [r[3] for r in rows if r[3] is not None]  # used values, needed to scale the y axis

        # pick the y axis limits (always show at least 0 to 10 C, with 1 C of margin around the data)
        lo = min([0.0] + [v - 1 for v in vals])
        hi = max([10.0] + [v + 1 for v in vals])

        # mark the moments the door was open with amber triangles near the bottom of the chart
        if rows:
            dx = [x for x, r in zip(xs, rows) if r[4]]
            if dx:
                ax.plot(dx, [lo + 0.4] * len(dx), "v", color=COL["AMBER"], label="Door open")

        # axis labels, legend and grid
        ax.set_ylim(lo, hi)
        ax.set_ylabel("Temperature (C)")
        ax.xaxis.set_major_formatter(mdates.DateFormatter("%H:%M"))  # show the time as hours:minutes
        ax.legend(loc="upper left", fontsize=7, ncol=5)
        ax.grid(alpha=0.3)

        # fit the layout and redraw when the GUI is idle
        self.fig.tight_layout()
        self.canvas.draw_idle()

    # a function to refill the alerts table with the latest alerts
    def fill_table(self):
        self.table.delete(*self.table.get_children())  # clear the old rows first
        for ts, level, state, key, msg in self.hub.db.latest_alerts():
            self.table.insert("", "end", values=(datetime.fromtimestamp(ts).strftime("%m-%d %H:%M:%S"),
                                                 level, state, key, msg))

    # a function to export the trip data as a CSV report (runs when the export button is clicked)
    def export(self):
        # ask the user where to save the file (default name is coldguard_trip.csv)
        path = filedialog.asksaveasfilename(defaultextension=".csv", filetypes=[("CSV", "*.csv")],
                                            initialfile="coldguard_trip.csv")
        if path:  # an empty path means the user cancelled
            try:
                self.hub.db.export_csv(path, cfg.RANGE_MIN_C, cfg.RANGE_MAX_C, cfg.SAMPLE_INTERVAL_S)
                messagebox.showinfo("Export", "Saved " + path)
            except Exception as exc:
                messagebox.showerror("Export failed", str(exc))  # tell the user why the export failed

    # a function to start a new trip (runs when the new trip button is clicked)
    def new_trip(self):
        # ask for confirmation first, since reports will only cover data from now on
        if messagebox.askyesno("New trip", "Start a new trip? Reports will cover only data from now on."):
            self.hub.db.new_trip()


# program entry point (only runs when this file is executed directly)
if __name__ == "__main__":
    hub = ColdGuard()  # create the hub
    hub.start()  # start collecting data from the cargo node
    root = tk.Tk()  # create the main window
    Dashboard(root, hub)  # build the dashboard inside the window
    root.mainloop()  # hand control to the Tk event loop
