// SIT210 Task 11.1 - ColdGuard cargo node (Arduino Nano 33 IoT)
// reads two DS18B20 probes and a reed switch, decides the status locally (green / amber / red),
// shows it on three LEDs and a buzzer, and publishes readings and events to the hub over MQTT.
// every reading is stored in a RAM queue first, then sent (store-and-forward), so a hub or
// Wi-Fi outage never loses data and never stops the local alarm.

#include <WiFiNINA.h>            // WiFi library for the Nano 33 IoT
#include <PubSubClient.h>        // MQTT client library
#include <OneWire.h>             // 1-Wire bus library (DS18B20 probes)
#include <DallasTemperature.h>   // DS18B20 temperature library
#include <Adafruit_SleepyDog.h>  // hardware watchdog timer
#include "arduino_secrets.h"     // defines SECRET_SSID, SECRET_PASS, SECRET_BROKER_IP, SECRET_MQTT_USER, SECRET_MQTT_PASS
#include "config.h"              // pins, thresholds, timings and topics

#if NONBLOCKING_WIFI
#include <utility/wifi_drv.h>    // lets the Wi-Fi connection start without waiting for it to finish
#endif
#if USE_SD
#include <SPI.h>
#include <SD.h>
#endif

// ---------------------------------------------------------------- status and condition flags
enum Status : uint8_t { ST_GREEN = 0, ST_AMBER = 1, ST_RED = 2 };
const char *const STATUS_NAME[] = {"GREEN", "AMBER", "RED"};

const uint8_t F_PROBE_A = 0x01;    // probe A invalid, running on probe B
const uint8_t F_PROBE_B = 0x02;    // probe B invalid, running on probe A
const uint8_t F_MISMATCH = 0x04;   // probes differ by more than the limit
const uint8_t F_DOOR = 0x08;       // door open longer than the timeout
const uint8_t F_TREND = 0x10;      // temperature heading toward a limit
const uint8_t F_EXCURSION = 0x20;  // out of range for longer than the time limit
const uint8_t F_BOTH = 0x40;       // both probes invalid
const uint8_t F_TEMP = 0x80;       // temperature at the warning threshold or out of range

// text used when a condition is raised (one event is published the moment a flag turns ON)
struct FlagInfo
{
    uint8_t bit;
    const char *type;
    const char *severity;
    const char *detail;
};
const FlagInfo FLAG_INFO[] = {
    {F_BOTH, "SENSOR_FAULT", "CRITICAL", "Both probes invalid"},
    {F_PROBE_A, "PROBE_A_FAULT", "WARNING", "Probe A invalid, running on probe B"},
    {F_PROBE_B, "PROBE_B_FAULT", "WARNING", "Probe B invalid, running on probe A"},
    {F_MISMATCH, "SENSOR_MISMATCH", "WARNING", "Probes disagree by more than the limit"},
    {F_EXCURSION, "EXCURSION", "CRITICAL", "Temperature out of range beyond the time limit"},
    {F_DOOR, "DOOR_OPEN", "WARNING", "Door open longer than the timeout"},
    {F_TREND, "TREND_WARNING", "WARNING", "Temperature trending toward a limit"},
    {F_TEMP, "TEMP_WARNING", "WARNING", "Temperature at or beyond the warning threshold"},
};

// one stored reading (kept in the RAM queue until it has been sent)
struct Record
{
    uint32_t seq;          // sequence number, lets the hub spot missing readings
    uint32_t ts;           // Unix time when the reading was taken (0 if the clock is not synced yet)
    uint32_t up;           // node uptime in ms when the reading was taken
    float ta, tb;          // probe readings in C (NAN if invalid)
    float temp;            // temperature used for the decision (NAN if both probes invalid)
    float rate;            // rate of change in C per minute
    uint8_t door;          // 1 = door open
    uint8_t status;        // ST_GREEN, ST_AMBER or ST_RED
    uint8_t flags;         // all conditions active during this reading
    uint8_t newFlags;      // conditions that turned ON during this reading (published as events)
    uint8_t resetCause;    // 0 none, 1 power-on, 2 watchdog, 3 other (set on the first reading after boot)
    uint8_t recovered;     // 1 = status returned to green during this reading
};

// ---------------------------------------------------------------- objects
WiFiClient wifiClient;            // WiFi client used by the MQTT client
PubSubClient mqtt(wifiClient);    // MQTT client that runs on top of the WiFi client
OneWire oneWire(PIN_ONEWIRE);     // 1-Wire bus on the probe pin
DallasTemperature sensors(&oneWire);
DeviceAddress addrA = PROBE_A_ADDR;   // fixed ROM address of probe A
DeviceAddress addrB = PROBE_B_ADDR;   // fixed ROM address of probe B

// ---------------------------------------------------------------- global state
Record queueBuf[QUEUE_SIZE];      // ring buffer of readings waiting to be sent
uint16_t qHead = 0;               // index of the oldest reading
uint16_t qCount = 0;              // number of readings waiting
uint32_t qDropped = 0;            // readings lost because the queue overflowed
uint32_t seqCounter = 0;          // next sequence number

uint8_t curStatus = ST_AMBER;     // start in amber: the default state on doubt is never green
uint8_t curFlags = 0;             // conditions active right now
uint8_t prevFlags = 0;            // conditions active during the previous reading
unsigned long statusSince = 0;    // time (ms) of the last status change
bool haveClassified = false;      // true after the first reading has been classified
uint8_t bootCause = 0;            // reset cause, attached to the first reading

bool okA = false, okB = false;    // latest probe validity (used for the health message)
bool outActive = false;           // true while the temperature is out of range
unsigned long outSince = 0;       // time (ms) the temperature went out of range
bool doorWasOpen = false;
unsigned long doorOpenSince = 0;  // time (ms) the door was opened

float histT[RATE_WINDOW];         // recent temperatures for the rate of change
unsigned long histMs[RATE_WINDOW];
uint8_t histCount = 0, histHead = 0;

bool timeKnown = false;           // true once the hub has sent the time
unsigned long epochBase = 0;      // Unix time at the moment of sync
unsigned long millisBase = 0;     // millis() at the moment of sync

unsigned long lastCycle = 0;      // time (ms) the last cycle started
unsigned long convStart = 0;      // time (ms) the probe conversion started
bool convPending = false;         // true while waiting for the probes to finish converting
unsigned long lastWifiTry = 0, lastMqttTry = 0, lastHealth = 0, lastSdTry = 0;
bool sdOk = false;

// ---------------------------------------------------------------- helpers

// current Unix time, or 0 if the hub has not sent the time yet
unsigned long nowEpoch()
{
    if (!timeKnown)
        return 0;
    return epochBase + (millis() - millisBase) / 1000UL;
}

// a probe reading is valid only if it is a real temperature (rejects -127 disconnected and 85 power-on)
bool validTemp(float t)
{
    if (isnan(t))
        return false;
    if (t <= -55.0f || t >= 125.0f)
        return false;
    if (t == 85.0f)
        return false;
    return true;
}

// writes a temperature with 2 decimals as text, or "null" if it is not a number (used in the JSON)
void fmtTemp(float v, char *out, size_t n)
{
    if (isnan(v))
    {
        strncpy(out, "null", n);
        out[n - 1] = '\0';
        return;
    }
    long scaled = lroundf(v * 100.0f);
    snprintf(out, n, "%s%ld.%02ld", scaled < 0 ? "-" : "", labs(scaled) / 100, labs(scaled) % 100);
}

// reads why the board last restarted (1 power-on, 2 watchdog, 3 other)
uint8_t readResetCause()
{
    uint8_t rc = PM->RCAUSE.reg;
    if (rc & PM_RCAUSE_WDT)
        return 2;
    if (rc & (PM_RCAUSE_POR | PM_RCAUSE_BOD12 | PM_RCAUSE_BOD33))
        return 1;
    return 3;
}

// ---------------------------------------------------------------- rate of change

// stores the latest temperature in the history buffer
void pushHistory(float t, unsigned long ms)
{
    histT[histHead] = t;
    histMs[histHead] = ms;
    histHead = (histHead + 1) % RATE_WINDOW;
    if (histCount < RATE_WINDOW)
        histCount++;
}

// returns the rate of change in C per minute across the history window
float computeRate()
{
    if (histCount < 3)
        return 0.0f;
    uint8_t newest = (histHead + RATE_WINDOW - 1) % RATE_WINDOW;
    uint8_t oldest = (histHead + RATE_WINDOW - histCount) % RATE_WINDOW;
    float dtMin = (histMs[newest] - histMs[oldest]) / 60000.0f;
    if (dtMin < 0.25f)
        return 0.0f;
    return (histT[newest] - histT[oldest]) / dtMin;
}

// ---------------------------------------------------------------- store-and-forward queue

// adds a reading to the queue (the oldest reading is dropped if the queue is full)
void enqueue(const Record &r)
{
    if (qCount == QUEUE_SIZE)
    {
        qHead = (qHead + 1) % QUEUE_SIZE;
        qCount--;
        qDropped++;
    }
    queueBuf[(qHead + qCount) % QUEUE_SIZE] = r;
    qCount++;
}

// removes the oldest reading from the queue
void dequeue()
{
    qHead = (qHead + 1) % QUEUE_SIZE;
    qCount--;
}

// ---------------------------------------------------------------- optional microSD log
#if USE_SD
void sdInit()
{
    sdOk = SD.begin(PIN_SD_CS);
    lastSdTry = millis();
}

// appends one reading to coldguard.csv (retries the card every 30 s if it failed)
void sdLog(const Record &r)
{
    if (!sdOk)
    {
        if (millis() - lastSdTry > 30000UL)
            sdInit();
        if (!sdOk)
            return;
    }
    File f = SD.open("coldguard.csv", FILE_WRITE);
    if (!f)
    {
        sdOk = false;
        return;
    }
    f.print(r.seq);
    f.print(',');
    f.print(r.ts);
    f.print(',');
    f.print(r.ta, 2);
    f.print(',');
    f.print(r.tb, 2);
    f.print(',');
    f.print(r.temp, 2);
    f.print(',');
    f.print(r.door);
    f.print(',');
    f.println(STATUS_NAME[r.status]);
    f.close();
}
#endif

// ---------------------------------------------------------------- reading and classification

// takes one reading from both probes and the door, classifies the status and queues the result
void takeReading()
{
    unsigned long now = millis();

    // read the probes by their fixed addresses (an unplugged probe returns -127)
    float ra = sensors.getTempC(addrA);
    float rb = sensors.getTempC(addrB);
    okA = validTemp(ra);
    okB = validTemp(rb);
    float ta = okA ? ra + OFFSET_A_C : NAN;
    float tb = okB ? rb + OFFSET_B_C : NAN;

    // door: the reed switch is closed (LOW) when the magnet is next to it, so HIGH means open
    bool doorOpen = (digitalRead(PIN_REED) == HIGH);
    if (doorOpen && !doorWasOpen)
        doorOpenSince = now;
    doorWasOpen = doorOpen;

    uint8_t flags = 0;
    float used = NAN;                                  // temperature used for the decision
    const float mid = (RANGE_MIN_C + RANGE_MAX_C) / 2.0f;

    if (okA && okB)
    {
        if (fabsf(ta - tb) > MISMATCH_LIMIT_C)
        {
            // probes disagree: flag it and use the reading that is worse (further from the middle of the range)
            flags |= F_MISMATCH;
            used = (fabsf(ta - mid) >= fabsf(tb - mid)) ? ta : tb;
        }
        else
        {
            used = (ta + tb) / 2.0f;                   // probes agree: use the average
        }
    }
    else if (okA)
    {
        flags |= F_PROBE_B;                            // probe B failed, continue on probe A
        used = ta;
    }
    else if (okB)
    {
        flags |= F_PROBE_A;                            // probe A failed, continue on probe B
        used = tb;
    }
    else
    {
        flags |= F_BOTH;                               // no valid probe at all
    }

    float rate = 0.0f;
    if (!isnan(used))
    {
        pushHistory(used, now);
        rate = computeRate();

        bool out = (used < RANGE_MIN_C || used > RANGE_MAX_C);
        bool warn = (used >= WARN_HIGH_C || used <= WARN_LOW_C);

        // time-based excursion: out of range for longer than the limit
        if (out)
        {
            if (!outActive)
            {
                outActive = true;
                outSince = now;
            }
            if (now - outSince >= EXCURSION_LIMIT_MS)
                flags |= F_EXCURSION;
        }
        else
        {
            outActive = false;
        }
        if (out || warn)
            flags |= F_TEMP;

        // trend: still in range, but a limit will be reached within the horizon at the current rate
        if (!out && fabsf(rate) >= TREND_MIN_RATE)
        {
            float projected = used + rate * TREND_HORIZON_MIN;
            if ((rate > 0 && projected > RANGE_MAX_C) || (rate < 0 && projected < RANGE_MIN_C))
                flags |= F_TREND;
        }
    }

    // door open longer than the timeout
    if (doorOpen && (now - doorOpenSince >= DOOR_TIMEOUT_MS))
        flags |= F_DOOR;

    // classify: amber for any warning, red for an excursion, a total sensor fault, or an overdue door with a rising temperature
    uint8_t status = ST_GREEN;
    if (flags & (F_PROBE_A | F_PROBE_B | F_MISMATCH | F_DOOR | F_TREND | F_TEMP))
        status = ST_AMBER;
    if ((flags & (F_EXCURSION | F_BOTH)) || ((flags & F_DOOR) && rate >= DOOR_RISE_RATE))
        status = ST_RED;

    // build the record
    Record r = {};
    r.seq = seqCounter++;
    r.ts = (uint32_t)nowEpoch();
    r.up = (uint32_t)now;
    r.ta = ta;
    r.tb = tb;
    r.temp = used;
    r.rate = rate;
    r.door = doorOpen ? 1 : 0;
    r.status = status;
    r.flags = flags;
    r.newFlags = flags & ~prevFlags;
    r.resetCause = bootCause;
    r.recovered = (haveClassified && status == ST_GREEN && curStatus != ST_GREEN) ? 1 : 0;
    bootCause = 0;                                     // the reset cause is reported once only

    // update the state used by the LEDs and buzzer
    if (status != curStatus || !haveClassified)
        statusSince = now;
    curStatus = status;
    curFlags = flags;
    prevFlags = flags;
    haveClassified = true;

    enqueue(r);                                        // store first, then publish
#if USE_SD
    sdLog(r);
#endif

#if DEBUG_SERIAL
    char a[12], b[12], t[12];
    fmtTemp(ta, a, sizeof a);
    fmtTemp(tb, b, sizeof b);
    fmtTemp(used, t, sizeof t);
    Serial.print("seq ");
    Serial.print(r.seq);
    Serial.print(" A=");
    Serial.print(a);
    Serial.print(" B=");
    Serial.print(b);
    Serial.print(" used=");
    Serial.print(t);
    Serial.print(" door=");
    Serial.print(r.door);
    Serial.print(" status=");
    Serial.print(STATUS_NAME[status]);
    Serial.print(" flags=0x");
    Serial.print(flags, HEX);
    Serial.print(" queued=");
    Serial.println(qCount);
#endif
}

// ---------------------------------------------------------------- LEDs and buzzer (local alarm, no network needed)

// updates the three LEDs and the buzzer for the current status without blocking
//   green              : green LED on
//   amber warning      : amber LED on, one short beep when it starts
//   amber probe fault  : amber LED blinks, short beep every 10 s
//   red excursion      : red LED on, buzzer 0.5 s on / 0.5 s off
//   red sensor fault   : red LED blinks fast, buzzer follows the LED
void updateOutputs()
{
    unsigned long now = millis();
    bool g = false, a = false, r = false, b = false;

    switch (curStatus)
    {
    case ST_GREEN:
        g = true;
        break;
    case ST_AMBER:
        if (curFlags & (F_PROBE_A | F_PROBE_B | F_MISMATCH))
        {
            a = ((now / 500UL) % 2UL) == 0;
            b = (now % 10000UL) < 150UL;
        }
        else
        {
            a = true;
            b = (now - statusSince) < 150UL;
        }
        break;
    default:
        if (curFlags & F_BOTH)
        {
            r = ((now / 250UL) % 2UL) == 0;
            b = r;
        }
        else
        {
            r = true;
            b = (now % 1000UL) < 500UL;
        }
        break;
    }

    digitalWrite(PIN_LED_GREEN, g ? HIGH : LOW);
    digitalWrite(PIN_LED_AMBER, a ? HIGH : LOW);
    digitalWrite(PIN_LED_RED, r ? HIGH : LOW);
    digitalWrite(PIN_BUZZER, b ? HIGH : LOW);
}

// short start-up test so the driver can see all three LEDs and the buzzer work
void lampTest()
{
    const uint8_t leds[3] = {PIN_LED_GREEN, PIN_LED_AMBER, PIN_LED_RED};
    for (uint8_t i = 0; i < 3; i++)
    {
        digitalWrite(leds[i], HIGH);
        delay(250);
        digitalWrite(leds[i], LOW);
    }
    digitalWrite(PIN_BUZZER, HIGH);
    delay(100);
    digitalWrite(PIN_BUZZER, LOW);
}

// ---------------------------------------------------------------- publishing

// publishes one event (a condition that has just started, a reset, or a recovery)
bool publishEvent(const Record &r, const char *type, const char *severity, const char *detail)
{
    char buf[220];
    snprintf(buf, sizeof buf,
             "{\"seq\":%lu,\"ts\":%lu,\"up\":%lu,\"type\":\"%s\",\"severity\":\"%s\",\"status\":\"%s\",\"detail\":\"%s\"}",
             (unsigned long)r.seq, (unsigned long)r.ts, (unsigned long)r.up,
             type, severity, STATUS_NAME[r.status], detail);
    return mqtt.publish(TOPIC_EVENT, buf);
}

// publishes a stored reading as telemetry, followed by any events attached to it
bool publishRecord(const Record &r)
{
    char a[12], b[12], t[12], rt[12], buf[256];
    fmtTemp(r.ta, a, sizeof a);
    fmtTemp(r.tb, b, sizeof b);
    fmtTemp(r.temp, t, sizeof t);
    fmtTemp(r.rate, rt, sizeof rt);

    snprintf(buf, sizeof buf,
             "{\"seq\":%lu,\"ts\":%lu,\"up\":%lu,\"ta\":%s,\"tb\":%s,\"t\":%s,\"rate\":%s,\"door\":%u,\"status\":\"%s\",\"flags\":%u}",
             (unsigned long)r.seq, (unsigned long)r.ts, (unsigned long)r.up,
             a, b, t, rt, r.door, STATUS_NAME[r.status], r.flags);
    if (!mqtt.publish(TOPIC_TELEMETRY, buf))
        return false;

    // events for every condition that turned ON during this reading
    for (uint8_t i = 0; i < sizeof(FLAG_INFO) / sizeof(FLAG_INFO[0]); i++)
    {
        if (r.newFlags & FLAG_INFO[i].bit)
        {
            if (!publishEvent(r, FLAG_INFO[i].type, FLAG_INFO[i].severity, FLAG_INFO[i].detail))
                return false;
        }
    }
    if (r.resetCause == 1 && !publishEvent(r, "NODE_RESET", "INFO", "Power-on reset"))
        return false;
    if (r.resetCause == 2 && !publishEvent(r, "NODE_RESET", "WARNING", "Watchdog reset: node hung and recovered"))
        return false;
    if (r.resetCause == 3 && !publishEvent(r, "NODE_RESET", "INFO", "Reset (external or software)"))
        return false;
    if (r.recovered && !publishEvent(r, "RECOVERED", "INFO", "Back in range and stable"))
        return false;
    return true;
}

// sends queued readings, oldest first, a few per pass so the loop never blocks for long
void flushQueue()
{
    for (uint8_t i = 0; i < FLUSH_PER_LOOP && qCount > 0; i++)
    {
        if (!publishRecord(queueBuf[qHead]))
            break;                                     // keep it in the queue and retry on the next pass
        dequeue();
        Watchdog.reset();
    }
}

// publishes the health of each part of the node (not queued: it only describes the present)
void publishHealth(unsigned long now)
{
    if (now - lastHealth < HEALTH_INTERVAL_MS)
        return;
    lastHealth = now;

    const char *sd = USE_SD ? (sdOk ? "OK" : "FAULT") : "NA";
    char buf[240];
    snprintf(buf, sizeof buf,
             "{\"seq\":%lu,\"ts\":%lu,\"up\":%lu,\"probeA\":\"%s\",\"probeB\":\"%s\",\"door\":\"OK\",\"sd\":\"%s\",\"rssi\":%ld,\"queued\":%u,\"dropped\":%lu}",
             (unsigned long)seqCounter, nowEpoch(), now,
             okA ? "OK" : "FAULT", okB ? "OK" : "FAULT", sd,
             (long)WiFi.RSSI(), qCount, (unsigned long)qDropped);
    mqtt.publish(TOPIC_HEALTH, buf);
}

// ---------------------------------------------------------------- network

// runs when a message arrives: the hub publishes the Unix time (retained) so the node can timestamp readings
void onMessage(char *topic, byte *payload, unsigned int length)
{
    if (strcmp(topic, TOPIC_TIME) != 0)
        return;
    char msg[16];
    unsigned int n = length < sizeof(msg) - 1 ? length : sizeof(msg) - 1;
    memcpy(msg, payload, n);
    msg[n] = '\0';
    unsigned long epoch = strtoul(msg, NULL, 10);
    if (epoch > 1700000000UL)                          // ignore anything that is not a plausible time
    {
        epochBase = epoch;
        millisBase = millis();
        timeKnown = true;
    }
}

// starts the Wi-Fi connection (does not wait for it to finish when NONBLOCKING_WIFI is 1)
void startWifi()
{
#if NONBLOCKING_WIFI
    WiFiDrv::wifiSetPassphrase(SECRET_SSID, strlen(SECRET_SSID), SECRET_PASS, strlen(SECRET_PASS));
#else
    WiFi.setTimeout(4000);
    WiFi.begin(SECRET_SSID, SECRET_PASS);
#endif
}

// connects to the broker and subscribes to the time topic
void connectMqtt()
{
    if (mqtt.connect(MQTT_CLIENT_ID, SECRET_MQTT_USER, SECRET_MQTT_PASS))
        mqtt.subscribe(TOPIC_TIME);
}

// keeps Wi-Fi and MQTT connected, retrying on a timer so the loop is never held up for long
void maintainNetwork(unsigned long now)
{
    if (WiFi.status() != WL_CONNECTED)
    {
        if (now - lastWifiTry >= WIFI_RETRY_MS)
        {
            lastWifiTry = now;
            Watchdog.reset();
            startWifi();
            Watchdog.reset();
        }
        return;
    }
    if (!mqtt.connected() && now - lastMqttTry >= MQTT_RETRY_MS)
    {
        lastMqttTry = now;
        Watchdog.reset();
        connectMqtt();
        Watchdog.reset();
    }
}

// ---------------------------------------------------------------- setup and loop

void setup()
{
    Serial.begin(115200);
    while (!Serial && millis() < 2000)
    {
        // wait up to 2 seconds for the Serial Monitor
    }

    pinMode(PIN_LED_GREEN, OUTPUT);
    pinMode(PIN_LED_AMBER, OUTPUT);
    pinMode(PIN_LED_RED, OUTPUT);
    pinMode(PIN_BUZZER, OUTPUT);
    pinMode(PIN_REED, INPUT_PULLUP);
    lampTest();

    bootCause = readResetCause();                      // why did the board start?

    sensors.begin();
    sensors.setResolution(12);
    sensors.setWaitForConversion(false);               // never wait 750 ms inside requestTemperatures()

#if USE_SD
    sdInit();
#endif

    IPAddress brokerIp;
    brokerIp.fromString(SECRET_BROKER_IP);
    mqtt.setServer(brokerIp, 1883);
    mqtt.setCallback(onMessage);
    mqtt.setBufferSize(512);
    mqtt.setKeepAlive(15);
    mqtt.setSocketTimeout(2);                          // keep connection attempts short

    WiFi.status();                                     // wakes up the Wi-Fi module
    startWifi();

    lastCycle = millis() - SAMPLE_INTERVAL_MS;         // take the first reading straight away
    Watchdog.enable(WATCHDOG_MS);                      // from here a hung loop resets the board
    Serial.println("ColdGuard node ready");
}

void loop()
{
    Watchdog.reset();                                  // proves the loop is still running
    unsigned long now = millis();

    // 1) sampling: start a conversion every interval, read the result once it is ready
    if (!convPending && now - lastCycle >= SAMPLE_INTERVAL_MS)
    {
        sensors.requestTemperatures();
        convPending = true;
        convStart = now;
        lastCycle = now;
    }
    if (convPending && now - convStart >= CONVERSION_MS)
    {
        convPending = false;
        takeReading();
    }

    // 2) local alarm: works with no network
    updateOutputs();

    // 3) network: reconnect when needed, then send what is queued
    maintainNetwork(now);
    if (mqtt.connected())
    {
        mqtt.loop();
        flushQueue();
        publishHealth(now);
    }
}f
