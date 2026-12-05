# import the os library to read the environment variables and build the database file path (configuration)
import os

# MQTT (Mosquitto on this Pi)
MQTT_HOST = "localhost"    # the broker runs on the same Raspberry Pi as the hub
MQTT_PORT = 1883           # standard MQTT port (matches the listener in mosquitto.conf)
# the user name and password come from environment variables so no real password is stored in the code
MQTT_USER = os.environ.get("COLDGUARD_MQTT_USER", "coldguard")    # uses "coldguard" if the variable is not set
MQTT_PASS = os.environ.get("COLDGUARD_MQTT_PASS", "CHANGE_ME")    # set it with: export COLDGUARD_MQTT_PASS=yourpassword

# the MQTT topics (they must match the topics in config.h on the node and in flow.json)
TOPIC_NODE = "coldguard/node1/#"                  # everything the node publishes
TOPIC_TELEMETRY = "coldguard/node1/telemetry"     # a reading every 5 s (temperatures, door, status)
TOPIC_EVENT = "coldguard/node1/event"             # a condition that has just started, a reset, or a recovery
TOPIC_HEALTH = "coldguard/node1/health"           # the state of the probes, door sensor and SD card
TOPIC_TIME = "coldguard/time"                     # hub -> node, retained, plain Unix time
TOPIC_ALERTS = "coldguard/alerts"                 # hub -> Node-RED (sends the email)

# the database file is saved in the same folder as this file
DB_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "coldguard.db")

# thresholds (they must match the values in config.h on the node)
RANGE_MIN_C = 2.0                # lowest safe temperature in C
RANGE_MAX_C = 8.0                # highest safe temperature in C
MISMATCH_LIMIT_C = 1.0           # the two probes may differ by this much before it counts as a mismatch
EXCURSION_LIMIT_S = 300          # out of range this long -> critical
DOOR_TIMEOUT_S = 60              # door open this long -> warning
SAMPLE_INTERVAL_S = 5            # must equal SAMPLE_INTERVAL_MS / 1000 on the node
NODE_SILENT_INTERVALS = 3        # no message for this many intervals -> node link fault
TIME_PUBLISH_S = 10              # how often the hub publishes the time
RENOTIFY_S = 1800                # repeat a still-active warning/critical alert every 30 min

# alerts
# key: (level, text). Level "info" shows on the dashboard but is NOT emailed (flow.json only
# sends "warning" and "critical"). Change a level here to change what gets emailed.
ALERTS = {
    "SENSOR_FAULT":    ("critical", "Both probes invalid - no reliable temperature"),      # emailed
    "PROBE_A_FAULT":   ("warning",  "Probe A invalid, running on probe B"),               # emailed
    "PROBE_B_FAULT":   ("warning",  "Probe B invalid, running on probe A"),               # emailed
    "SENSOR_MISMATCH": ("warning",  "Probes disagree by more than the limit"),            # emailed
    "EXCURSION":       ("critical", "Temperature out of range beyond the time limit"),    # emailed
    "DOOR_OPEN":       ("warning",  "Door open longer than the timeout"),                 # emailed
    "TREND_WARNING":   ("info",     "Temperature trending toward a limit"),               # dashboard only
    "TEMP_WARNING":    ("info",     "Temperature at or beyond the warning threshold"),    # dashboard only
}

# bit flags published by the node in telemetry "flags" (same values as in the sketch)
# the node packs all its active conditions into one number, the hub checks each bit to find which alert it means
FLAG_KEYS = {
    0x40: "SENSOR_FAULT",     # F_BOTH
    0x01: "PROBE_A_FAULT",    # F_PROBE_A
    0x02: "PROBE_B_FAULT",    # F_PROBE_B
    0x04: "SENSOR_MISMATCH",  # F_MISMATCH
    0x20: "EXCURSION",        # F_EXCURSION
    0x08: "DOOR_OPEN",        # F_DOOR
    0x10: "TREND_WARNING",    # F_TREND
    0x80: "TEMP_WARNING",     # F_TEMP
}
