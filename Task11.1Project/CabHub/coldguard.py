"""
    python3 coldguard.py     run without a window (alerts and logging only)
    python3 gui.py           run with the dashboard
"""
# import the libraries used by the hub (configuration)
import json        # reads and writes the JSON messages
import threading   # runs the watchdog in the background and protects shared data with a lock
import time        # gives the current time and lets the code wait

import paho.mqtt.client as mqtt   # MQTT client library (talks to the Mosquitto broker)

import config as cfg              # thresholds, topics and alert settings
from database import Database     # stores readings, events and alerts in SQLite


# a function to check a temperature (takes the raw value from the JSON message as a parametric input)
def num(v):
    """A temperature we can trust, or None (JSON null, wrong type, or impossible value)."""
    # keep the value only if it is a number inside the sensor's real range, otherwise return None
    return float(v) if isinstance(v, (int, float)) and -55 < v < 125 else None


# a function to pick the riskier of the two probe readings (takes probe A and probe B as parametric inputs)
def worse(a, b):
    """The reading further from the middle of the safe range (the riskier one)."""
    vals = [v for v in (a, b) if v is not None]       # keep only the probes that gave a valid reading
    mid = (cfg.RANGE_MIN_C + cfg.RANGE_MAX_C) / 2     # middle of the safe range (5 C for 2-8 C)
    # return the reading furthest from the middle, or None if neither probe is valid
    return max(vals, key=lambda v: abs(v - mid)) if vals else None


# a function to turn a temperature into text for the alert message (takes the temperature as a parametric input)
def show(v):
    return "fault" if v is None else f"{v:.1f}"       # "fault" if there is no reading, otherwise 1 decimal place


# the hub: receives the node's messages, stores them and decides when to raise an alert
class ColdGuard:
    # sets up the database, the shared state and the MQTT client (runs once when the hub is created)
    def __init__(self):
        self.db = Database(cfg.DB_FILE)    # open the SQLite database file
        self.lock = threading.Lock()       # stops two threads changing the same data at the same time
        self.latest = None        # newest reading (dict)
        self.health = {}          # last health message from the node
        self.last_rx = 0.0        # when we last heard anything from the node
        self.link = "WAITING"     # WAITING / OK / FAULT
        self.active = {}          # alert key -> {"level", "notified"}
        self.last_seq = None      # sequence number of the previous reading (used to spot missing readings)
        self.out_since = None     # hub's own excursion timer
        self.door_since = None    # hub's own door timer
        # create the MQTT client (version 2 of the callback API, with a name the broker can recognise)
        self.client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="coldguard-hub")

    # start up

    # a function to connect to Mosquitto and start the background work
    def start(self):
        self.client.username_pw_set(cfg.MQTT_USER, cfg.MQTT_PASS)   # log in to the broker
        self.client.on_connect = self.on_connect       # run on_connect when the connection is made
        self.client.on_message = self.on_message       # run on_message whenever a message arrives
        self.client.reconnect_delay_set(1, 30)         # if the link drops, retry after 1 s, then up to 30 s
        self.client.connect_async(cfg.MQTT_HOST, cfg.MQTT_PORT)   # start connecting without waiting
        self.client.loop_start()                       # run the MQTT network loop in its own thread
        # run the time publisher and node watchdog in the background (stops when the program stops)
        threading.Thread(target=self.background, daemon=True).start()

    # runs every time the connection to the broker is made or remade (subscribes to the node's topics)
    def on_connect(self, client, userdata, flags, reason_code, properties=None):
        # the broker refused the connection (usually a wrong user name or password)
        if getattr(reason_code, "is_failure", False):
            print("MQTT connection refused:", reason_code, "(check the user name and password)")
            return
        client.subscribe([(cfg.TOPIC_NODE, 1)])        # listen to everything the node publishes (QoS 1)
        print("Connected to Mosquitto, listening on", cfg.TOPIC_NODE)

    # incoming messages

    # runs for every message that arrives (takes the message as a parametric input)
    def on_message(self, client, userdata, msg):
        try:
            d = json.loads(msg.payload.decode("utf-8"))   # turn the message text into a dictionary
            if not isinstance(d, dict):                   # ignore anything that is not a JSON object
                return
            self.seen_node()                              # note that the node is alive
            # send the message to the right function depending on which topic it came from
            if msg.topic == cfg.TOPIC_TELEMETRY:
                self.handle_telemetry(d)
            elif msg.topic == cfg.TOPIC_EVENT:
                self.handle_event(d)
            elif msg.topic == cfg.TOPIC_HEALTH:
                self.health = d                           # keep the latest health message for the dashboard
        except Exception as exc:      # one bad message must never stop the hub
            print("Bad message on", msg.topic, "->", exc)

    # a function to record that the node just spoke (clears the node link alert if it was raised)
    def seen_node(self):
        with self.lock:                                   # take the lock so other threads wait
            self.last_rx = time.time()                    # remember the time of this message
            if self.link != "OK":                         # the link was down or unknown, so it is back now
                self.link = "OK"
                self.clear("NODE_LINK", "Cargo node link restored", self.last_rx)

    # a function to store one reading and check the alert rules (takes the telemetry message as a parametric input)
    def handle_telemetry(self, d):
        now = time.time()                                 # the time this message arrived
        seq, up = int(d["seq"]), int(d["up"])             # sequence number and node uptime (ms)
        ts = float(d.get("ts") or 0)                      # time the reading was taken (0 if the node has no clock yet)
        if ts < 1.6e9:
            ts = now                                      # node clock was not synced yet
        # probe A, probe B and the temperature the node used (None if invalid)
        ta, tb, t = num(d.get("ta")), num(d.get("tb")), num(d.get("t"))
        rate = num(d.get("rate"))                         # rate of change in C per minute
        door = 1 if d.get("door") else 0                  # 1 = door open
        status = str(d.get("status", "")).upper()         # the node's own status text
        if status not in ("GREEN", "AMBER", "RED"):
            status = "RED"                                # unknown status: fail safe
        flags = int(d.get("flags", 0))                    # the node's list of active conditions (bit flags)
        late = now - ts > 2 * cfg.SAMPLE_INTERVAL_S + 5   # a buffered reading delivered after an outage

        with self.lock:
            # store the reading (add_reading returns False if we already have it)
            if not self.db.add_reading(seq, up, ts, now, ta, tb, t, rate, door, status, flags, int(late)):
                return                                # duplicate delivery
            self.check_sequence(seq, ts)              # look for missing readings or a node restart
            # only treat it as the latest reading if it is newer than the one we already have
            if self.latest is None or ts >= self.latest["ts"]:
                self.latest = dict(ts=ts, ta=ta, tb=tb, t=t, rate=rate, door=door,
                                   status=status, flags=flags)
            self.update_alerts(ts, ta, tb, door, flags, late)   # raise or clear alerts for this reading

    # a function to store an event from the node (takes the event message as a parametric input)
    def handle_event(self, d):
        ts = float(d.get("ts") or 0)                      # time of the event (0 if the node has no clock yet)
        if ts < 1.6e9:
            ts = time.time()
        # event type, severity and a short description
        typ, sev, detail = str(d.get("type", "?")), str(d.get("severity", "INFO")), str(d.get("detail", ""))
        with self.lock:
            self.db.add_event(ts, d.get("seq"), typ, sev, detail)    # keep every event in the database
            if typ == "NODE_RESET":                   # the node rebooted: tell the operator once
                self.one_shot("NODE_RESET", sev.lower(), detail, ts)

    # a function to spot missing readings and node restarts (takes the sequence number and time as parametric inputs)
    def check_sequence(self, seq, ts):
        if self.last_seq is not None:                 # nothing to compare with on the very first reading
            if seq <= self.last_seq:                  # node restarted: its counter began again at 0
                self.db.add_event(ts, seq, "SEQ_RESTART", "INFO", f"sequence restarted ({self.last_seq} -> {seq})")
            elif seq > self.last_seq + 1:             # a number was skipped, so readings are missing
                self.one_shot("DATA_GAP", "info",
                              f"{seq - self.last_seq - 1} reading(s) missing (seq {self.last_seq} -> {seq})", ts)
        self.last_seq = seq                           # remember this number for the next reading

    # alert engine

    # a function to decide which alerts should be active for this reading (takes the reading values as parametric inputs)
    def update_alerts(self, ts, ta, tb, door, flags, late):
        # start with the conditions the node reports (each bit in flags matches one alert key)
        wanted = {key for bit, key in cfg.FLAG_KEYS.items() if flags & bit}   # what the node says

        # the hub's own checks (a second line of defence, independent of the node)
        if ta is None and tb is None:
            wanted.add("SENSOR_FAULT")                # both probes invalid
        elif ta is None:
            wanted.add("PROBE_A_FAULT")               # only probe A invalid
        elif tb is None:
            wanted.add("PROBE_B_FAULT")               # only probe B invalid
        elif abs(ta - tb) > cfg.MISMATCH_LIMIT_C:
            wanted.add("SENSOR_MISMATCH")             # both valid but too far apart

        # excursion: has the riskier probe been outside the safe range for too long?
        risky = worse(ta, tb)
        if risky is not None:
            if risky < cfg.RANGE_MIN_C or risky > cfg.RANGE_MAX_C:
                if self.out_since is None:
                    self.out_since = ts               # first reading out of range: start the timer
                if ts - self.out_since >= cfg.EXCURSION_LIMIT_S:
                    wanted.add("EXCURSION")
            else:
                self.out_since = None                 # back in range: reset the timer

        # door: has it been open longer than the timeout?
        if door:
            if self.door_since is None:
                self.door_since = ts                  # door just opened: start the timer
            if ts - self.door_since >= cfg.DOOR_TIMEOUT_S:
                wanted.add("DOOR_OPEN")
        else:
            self.door_since = None                    # door closed: reset the timer

        # text added to every alert so the email shows the situation at that moment
        context = f" [A {show(ta)} C, B {show(tb)} C, door {'open' if door else 'closed'}]"
        # raise every wanted alert and clear every alert that is no longer wanted
        for key, (level, text) in cfg.ALERTS.items():
            if key in wanted:
                self.raise_alert(key, level, text + context, ts, late)
            else:
                self.clear(key, f"{key} cleared", ts)

    # a function to raise an alert (takes the alert key, level, text, time and whether it is late as parametric inputs)
    def raise_alert(self, key, level, text, ts, late=False):
        now = time.time()
        st = self.active.get(key)                     # is this alert already active?
        if st is None:
            # new alert: remember it and send it once
            self.active[key] = {"level": level, "notified": now}
            self.emit(key, level, "raised", text + (" (delayed: recorded during an outage)" if late else ""), ts)
        elif level != "info" and now - st["notified"] >= cfg.RENOTIFY_S:
            # still active after a long time: send a reminder (info alerts never repeat)
            st["notified"] = now
            self.emit(key, level, "reminder", text, ts)

    # a function to clear an alert (takes the alert key, a message and the time as parametric inputs)
    def clear(self, key, text, ts):
        st = self.active.pop(key, None)               # remove it from the active list (None if it was not active)
        if st:
            self.emit(key, st["level"], "cleared", text, ts)   # only announce it if it was really active

    # a function to send an alert that has no "cleared" message, such as a node reset or missing readings
    def one_shot(self, key, level, text, ts):
        self.emit(key, level, "raised", text, ts)

    # a function to store an alert and send it to Node-RED (takes the alert details as parametric inputs)
    def emit(self, key, level, state, message, ts):
        """Store the alert and hand it to Node-RED (which emails warning and critical ones)."""
        self.db.add_alert(ts, key, level, state, message)     # save it in the database (alert log)
        print(f"[ALERT] {level:8} {state:8} {key}: {message}")   # show it in the terminal
        # publish it as JSON on the alerts topic (QoS 1), Node-RED listens here and sends the email
        self.client.publish(cfg.TOPIC_ALERTS, json.dumps(
            {"key": key, "level": level, "state": state, "message": message, "ts": ts}), qos=1)

    # time source and node watchdog

    # a function that runs forever in the background: publishes the time and watches the node link
    def background(self):
        last_time = 0.0                                              # when the time was last published
        silent_limit = cfg.NODE_SILENT_INTERVALS * cfg.SAMPLE_INTERVAL_S   # how long the node may stay quiet (s)
        while True:
            now = time.time()
            if now - last_time >= cfg.TIME_PUBLISH_S:     # the node has no clock; it learns the time here
                last_time = now
                # retained, so the node gets the time the moment it connects
                self.client.publish(cfg.TOPIC_TIME, str(int(now)), qos=1, retain=True)
            with self.lock:
                # no message for too long: raise the node link alert
                if self.last_rx and now - self.last_rx > silent_limit:
                    self.link = "FAULT"
                    self.raise_alert("NODE_LINK", "critical",
                                     f"No data from the cargo node for {now - self.last_rx:.0f} s "
                                     "(node power, Wi-Fi or radio fault)", now)
            time.sleep(1)                                 # check once per second

    # used by the dashboard

    # a function to give the dashboard a safe copy of the current state
    def snapshot(self):
        with self.lock:
            # stale = nothing heard from the node for too long (or never)
            stale = (self.last_rx == 0 or
                     time.time() - self.last_rx > cfg.NODE_SILENT_INTERVALS * cfg.SAMPLE_INTERVAL_S)
            level = "GREEN"                               # the worst colour among the active alerts
            for st in self.active.values():
                colour = {"critical": "RED"}.get(st["level"], "AMBER")   # critical = red, anything else = amber
                if colour == "RED" or level == "GREEN":
                    level = colour
            return dict(latest=dict(self.latest) if self.latest else None, stale=stale,
                        link=self.link, health=dict(self.health), hub_level=level)


# run the hub without a window when this file is run directly (python3 coldguard.py)
if __name__ == "__main__":
    ColdGuard().start()       # connect to Mosquitto and start the background work
    while True:
        time.sleep(1)         # keep the program alive (the real work happens in the other threads)
