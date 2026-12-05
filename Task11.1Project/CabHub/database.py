# import the libraries used for the database (configuration)
import csv         # writes the CSV report
import sqlite3     # the SQLite database library (the database is one file on the Pi)
import threading   # gives us a lock so two threads never use the database at the same time
import time        # gives the current time (used for trips and for the recent-readings window)
from datetime import datetime   # turns a Unix time into readable text

# the tables of the database (configuration)
#   readings : one row for every reading from the node (temperatures, door, status)
#   events   : things the node reports, such as a reset or a recovery
#   alerts   : every alert the hub raised or cleared (the alert log)
#   meta     : small settings, such as the time the current trip started
# UNIQUE(seq, up) stops the same reading being stored twice if it is delivered twice
SCHEMA = """
CREATE TABLE IF NOT EXISTS readings (
  id INTEGER PRIMARY KEY, seq INTEGER, up INTEGER, ts REAL, rx REAL,
  ta REAL, tb REAL, t REAL, rate REAL, door INTEGER, status TEXT, flags INTEGER, late INTEGER,
  UNIQUE(seq, up));
CREATE TABLE IF NOT EXISTS events (
  id INTEGER PRIMARY KEY, ts REAL, seq INTEGER, type TEXT, severity TEXT, detail TEXT);
CREATE TABLE IF NOT EXISTS alerts (
  id INTEGER PRIMARY KEY, ts REAL, key TEXT, level TEXT, state TEXT, message TEXT);
CREATE TABLE IF NOT EXISTS meta (k TEXT PRIMARY KEY, v TEXT);
"""


# a function to turn a Unix time into readable text (takes the time in seconds as a parametric input)
def stamp(ts):
    return datetime.fromtimestamp(ts).strftime("%Y-%m-%d %H:%M:%S")    # for example 2026-12-05 10:48:43


# the database: all reading, writing and exporting of data goes through this class
class Database:
    # opens the database file and creates the tables if they do not exist yet (runs once when it is created)
    def __init__(self, path):
        self.db = sqlite3.connect(path, check_same_thread=False)   # open the file (shared by the MQTT thread and the dashboard)
        self.lock = threading.Lock()                               # only one thread may use the database at a time
        with self.lock:
            self.db.executescript(SCHEMA)                          # create the four tables from SCHEMA
            self.db.commit()                                       # save the changes to the file

    # writing

    # a function to store one reading (takes every value of the reading as a parametric input)
    def add_reading(self, seq, up, ts, rx, ta, tb, t, rate, door, status, flags, late):
        """Returns False if this reading was already stored (duplicate delivery)."""
        with self.lock:
            # INSERT OR IGNORE skips the row instead of failing if (seq, up) is already in the table
            cur = self.db.execute(
                "INSERT OR IGNORE INTO readings(seq,up,ts,rx,ta,tb,t,rate,door,status,flags,late) "
                "VALUES (?,?,?,?,?,?,?,?,?,?,?,?)",
                (seq, up, ts, rx, ta, tb, t, rate, door, status, flags, late))   # the ? marks are filled with these values
            self.db.commit()
            return cur.rowcount == 1       # 1 row added = new reading, 0 = it was a duplicate

    # a function to store one event from the node (takes the event details as parametric inputs)
    def add_event(self, ts, seq, typ, severity, detail):
        with self.lock:
            self.db.execute("INSERT INTO events(ts,seq,type,severity,detail) VALUES (?,?,?,?,?)",
                            (ts, seq, typ, severity, detail))
            self.db.commit()

    # a function to store one alert in the alert log (takes the alert details as parametric inputs)
    def add_alert(self, ts, key, level, state, message):
        with self.lock:
            self.db.execute("INSERT INTO alerts(ts,key,level,state,message) VALUES (?,?,?,?,?)",
                            (ts, key, level, state, message))
            self.db.commit()

    # trips

    # a function to get the time the current trip started (0 means every reading counts)
    def trip_start(self):
        with self.lock:
            row = self.db.execute("SELECT v FROM meta WHERE k='trip_start'").fetchone()   # None if no trip was started yet
        return float(row[0]) if row else 0.0

    # a function to start a new trip from now (reports then only include data from this moment on)
    def new_trip(self):
        with self.lock:
            # INSERT OR REPLACE overwrites the old trip start time
            self.db.execute("INSERT OR REPLACE INTO meta(k,v) VALUES('trip_start',?)", (str(time.time()),))
            self.db.commit()

    # reading

    # a function to get the recent readings for the live chart (takes the number of minutes as a parametric input)
    def recent(self, minutes=30):
        with self.lock:
            return self.db.execute(
                "SELECT ts, ta, tb, t, door FROM readings WHERE ts >= ? ORDER BY ts",
                (time.time() - minutes * 60,)).fetchall()      # only readings from the last few minutes, oldest first

    # a function to get the newest alerts for the alert log (takes how many to return as a parametric input)
    def latest_alerts(self, n=60):
        with self.lock:
            return self.db.execute(
                "SELECT ts, level, state, key, message FROM alerts ORDER BY id DESC LIMIT ?", (n,)).fetchall()   # newest first

    # a function to work out the trip summary (takes the start time, the safe range and the sample interval as parametric inputs)
    def summary(self, start, range_min, range_max, interval_s):
        """Trip summary: min, max, average, time out of range (for the compliance record)."""
        with self.lock:
            # every reading since the trip started
            rows = self.db.execute(
                "SELECT ts, t FROM readings WHERE ts >= ? ORDER BY ts", (start,)).fetchall()
            # how many times an excursion alert was raised during the trip
            excursions = self.db.execute(
                "SELECT COUNT(*) FROM alerts WHERE ts >= ? AND key='EXCURSION' AND state='raised'",
                (start,)).fetchone()[0]
        temps = [r[1] for r in rows if r[1] is not None]     # only the readings that have a valid temperature
        out_s = gap_s = 0.0                                  # seconds out of range, seconds with no data
        # look at each reading together with the next one to work out how long each temperature lasted
        for (t0, v), (t1, _) in zip(rows, rows[1:]):
            dt = t1 - t0                                     # seconds until the next reading
            if dt > 3 * interval_s:
                gap_s += dt                      # data gap: not counted as in or out of range
            elif v is None or v < range_min or v > range_max:
                out_s += dt                      # unknown counts as out of range (fail safe)
        return {
            "readings": len(rows),                                       # how many readings there were
            "first": stamp(rows[0][0]) if rows else "-",                 # time of the first reading
            "last": stamp(rows[-1][0]) if rows else "-",                 # time of the last reading
            "min": min(temps) if temps else None,                        # lowest temperature
            "max": max(temps) if temps else None,                        # highest temperature
            "avg": sum(temps) / len(temps) if temps else None,           # average temperature
            "out_of_range_min": out_s / 60.0,                            # minutes outside the safe range
            "gap_min": gap_s / 60.0,                                     # minutes with no data
            "excursion_alerts": excursions,                              # number of excursion alerts
        }

    # a function to save the trip report as a CSV file (takes the file path, the safe range and the sample interval as parametric inputs)
    def export_csv(self, path, range_min, range_max, interval_s):
        start = self.trip_start()                                        # the report covers the current trip only
        s = self.summary(start, range_min, range_max, interval_s)        # the summary shown at the top of the file
        f = lambda v: "-" if v is None else f"{v:.2f} C"                 # a temperature as text, or "-" if there is none
        with self.lock:
            # every reading and every alert of the trip
            readings = self.db.execute(
                "SELECT ts, seq, ta, tb, t, rate, door, status, flags, late FROM readings "
                "WHERE ts >= ? ORDER BY ts", (start,)).fetchall()
            alerts = self.db.execute(
                "SELECT ts, level, state, key, message FROM alerts WHERE ts >= ? ORDER BY ts",
                (start,)).fetchall()
        with open(path, "w", newline="", encoding="utf-8") as fh:
            # the summary at the top of the file (lines starting with # are comments)
            fh.write(f"# ColdGuard trip summary\n# first reading: {s['first']}\n# last reading: {s['last']}\n")
            fh.write(f"# readings: {s['readings']}\n# minimum: {f(s['min'])}\n# maximum: {f(s['max'])}\n")
            fh.write(f"# average: {f(s['avg'])}\n# time out of range: {s['out_of_range_min']:.1f} min\n")
            fh.write(f"# logging gaps: {s['gap_min']:.1f} min\n# excursion alerts: {s['excursion_alerts']}\n")
            w = csv.writer(fh)
            # the table of readings (column names first, then one row per reading)
            w.writerow(["time", "seq", "probe_a_C", "probe_b_C", "used_C", "rate_C_per_min",
                        "door_open", "status", "flags", "delivered_late"])
            for ts, *rest in readings:
                w.writerow([stamp(ts), *rest])       # the time as readable text, then the other columns unchanged
            w.writerow([])                           # a blank line between the two tables
            # the alert log
            w.writerow(["# alerts"])
            w.writerow(["time", "level", "state", "key", "message"])
            for ts, *rest in alerts:
                w.writerow([stamp(ts), *rest])
