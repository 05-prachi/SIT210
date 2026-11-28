#include <WiFiNINA.h>         // WiFi library for the Nano 33 IoT
#include <PubSubClient.h>     // MQTT client library
#include "arduino_secrets.h"  // defines SECRET_SSID and SECRET_PASS

// define the pins for the ultrasonic sensor and the LEDs (configuration)
const int TRIG_PIN = 2;       // ultrasonic TRIG pin is connected to digital pin 2
const int ECHO_PIN = 3;       // ultrasonic ECHO pin is connected to digital pin 3
const int LED_BATHROOM = 4;   // bathroom LED is connected to digital pin 4
const int LED_HALLWAY = 5;    // hallway LED is connected to digital pin 5

// MQTT broker and topic settings (configuration)
const char *MQTT_BROKER = "broker.emqx.io";   // public MQTT broker
const int MQTT_PORT = 1883;                   // default unencrypted MQTT port
const char *TOPIC_WAVE = "ES/Prachi/Wave";    // topic published on a wave gesture
const char *TOPIC_PAT = "ES/Prachi/Pat";      // topic published on a pat gesture
const char *MY_NAME = "Prachi";               // message published on each gesture

// gesture detection settings (configuration)
// wave: hand passes through the sensor's view, staying between PAT_MAX_CM and WAVE_MAX_CM.
// pat:  hand comes close to the sensor (within PAT_MAX_CM) and then moves away.
const float PAT_MAX_CM = 10.0;              // hand within this distance (cm) counts as a pat
const float WAVE_MAX_CM = 30.0;             // maximum detection range (cm); hand beyond this is ignored
const unsigned long SAMPLE_MS = 50;         // time between distance readings
const unsigned long MIN_GESTURE_MS = 100;   // shorter than this is treated as noise
const unsigned long MAX_GESTURE_MS = 2000;  // longer than this is a held hand, ignored
const unsigned long COOLDOWN_MS = 1500;     // minimum time between gestures
const bool DEBUG_DISTANCE = false;          // set true to print every reading

WiFiClient wifiClient;          // WiFi client used for the network connection
PubSubClient mqtt(wifiClient);  // MQTT client that runs on top of the WiFi client

// global variables to track the gesture state
bool handPresent = false;        // true while a hand is inside the sensor's range
int missCount = 0;               // consecutive readings with no hand detected
float minDistance = 0;           // closest distance recorded during the current gesture
unsigned long handStart = 0;     // time (ms) when the hand first appeared
unsigned long lastGesture = 0;   // time (ms) of the last accepted gesture
unsigned long lastSample = 0;    // time (ms) of the last distance reading

// a function to turn both LEDs ON or OFF (takes true for ON, false for OFF)
void setLights(bool on)
{
    digitalWrite(LED_BATHROOM, on ? HIGH : LOW);  // bathroom LED follows the input
    digitalWrite(LED_HALLWAY, on ? HIGH : LOW);   // hallway LED follows the input
}

// returns distance in cm, or -1 if no echo was received
float readDistanceCm()
{
    // send a clean 10 microsecond pulse to trigger the sensor
    digitalWrite(TRIG_PIN, LOW);
    delayMicroseconds(2);
    digitalWrite(TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PIN, LOW);

    // measure how long the ECHO pin stays HIGH (the sound's round-trip time)
    unsigned long duration = pulseIn(ECHO_PIN, HIGH, 12000); // ~2m timeout
    if (duration == 0)
        return -1;  // no echo received before the timeout

    // convert time to distance: speed of sound is 0.0343 cm/us, divided by 2 for the round trip
    return duration * 0.0343 / 2.0;
}

// converts a WiFi status code into readable text for the Serial Monitor
const char *wifiStatusName(int s)
{
    switch (s)
    {
    case WL_IDLE_STATUS:
        return "IDLE";
    case WL_NO_SSID_AVAIL:
        return "NO_SSID_AVAIL";   // network name not found
    case WL_CONNECTED:
        return "CONNECTED";
    case WL_CONNECT_FAILED:
        return "CONNECT_FAILED";
    case WL_CONNECTION_LOST:
        return "CONNECTION_LOST";
    case WL_DISCONNECTED:
        return "DISCONNECTED";
    default:
        return "UNKNOWN";
    }
}

// handles the WiFi connection and reconnects if the link drops
void connectWiFi()
{
    // nothing to do if already connected
    if (WiFi.status() == WL_CONNECTED)
        return;

    Serial.println("Connecting to WiFi");
    int status = WL_IDLE_STATUS;

    // keep retrying every 3 seconds until connected
    while (status != WL_CONNECTED)
    {
        status = WiFi.begin(SECRET_SSID, SECRET_PASS);  // connect to the WPA/WPA2 network

        // print the status code and its name for debugging
        Serial.print("WiFi status code: ");
        Serial.print(status);
        Serial.print(" (");
        Serial.print(wifiStatusName(status));
        Serial.println(")");

        if (status != WL_CONNECTED)
            delay(3000);  // wait before trying again
    }

    // confirm the connection and show the assigned IP address
    Serial.print("WiFi connected, IP: ");
    Serial.println(WiFi.localIP());
}

// handles the MQTT broker connection and reconnects if it drops
void connectMQTT()
{
    // keep retrying until connected to the broker
    while (!mqtt.connected())
    {
        Serial.print("Connecting to MQTT broker...");

        // create a random client ID so it doesn't clash with other clients on the public broker
        String clientId = "nano33-" + String(random(0xffff), HEX);

        if (mqtt.connect(clientId.c_str()))
        {
            Serial.println("connected");

            // subscribe to both gesture topics to receive messages
            mqtt.subscribe(TOPIC_WAVE);
            mqtt.subscribe(TOPIC_PAT);
            Serial.print("Subscribed to ");
            Serial.print(TOPIC_WAVE);
            Serial.print(" and ");
            Serial.println(TOPIC_PAT);
        }
        else
        {
            // print the error code (rc) and retry after 3 seconds
            Serial.print("failed, rc=");
            Serial.print(mqtt.state());
            Serial.println(" retrying in 3 s");
            delay(3000);
        }
    }
}

// runs whenever a message arrives on a subscribed topic
void onMessage(char *topic, byte *payload, unsigned int length)
{
    // convert the raw payload bytes into a String
    String message;
    for (unsigned int i = 0; i < length; i++)
        message += (char)payload[i];

    // print the topic and message to the Serial Monitor
    Serial.print("Message on ");
    Serial.print(topic);
    Serial.print(": ");
    Serial.println(message);

    // wave message turns the lights ON
    if (strcmp(topic, TOPIC_WAVE) == 0)
    {
        setLights(true);
        Serial.println("Wave -- Lights ON");
    }
    // pat message turns the lights OFF
    else if (strcmp(topic, TOPIC_PAT) == 0)
    {
        setLights(false);
        Serial.println("Pat -- Lights OFF");
    }
}

// classifies a gesture once the hand leaves the sensor's view
void detectGesture()
{
    float d = readDistanceCm();  // take one distance reading
    if (DEBUG_DISTANCE)
        Serial.println(d);       // print every reading when debugging

    // a hand is present if the reading is valid and within range
    bool present = (d > 0 && d <= WAVE_MAX_CM);

    if (present)
    {
        missCount = 0;  // reset the miss counter, the hand is still there
        if (!handPresent)
        {
            // hand just appeared: start timing and record the first distance
            handPresent = true;
            handStart = millis();
            minDistance = d;
        }
        else if (d < minDistance)
        {
            // hand moved closer: keep track of the closest point
            minDistance = d;
        }
    }
    else if (handPresent)
    {
        missCount++;  // no hand detected this reading
        if (missCount >= 2) // hand has left the view (2 misses in a row avoids false exits)
        {
            handPresent = false;
            missCount = 0;

            // check that the gesture lasted a sensible amount of time
            unsigned long duration = millis() - handStart;
            bool validTime = duration >= MIN_GESTURE_MS && duration <= MAX_GESTURE_MS;

            // check that enough time has passed since the last gesture
            bool cooledDown = millis() - lastGesture >= COOLDOWN_MS;

            if (validTime && cooledDown)
            {
                lastGesture = millis();  // record when this gesture happened

                // hand came within pat range: publish a pat
                if (minDistance <= PAT_MAX_CM)
                {
                    Serial.println("Pat detected -- publishing");
                    mqtt.publish(TOPIC_PAT, MY_NAME);
                }
                // hand stayed farther away: publish a wave
                else
                {
                    Serial.println("Wave detected -- publishing");
                    mqtt.publish(TOPIC_WAVE, MY_NAME);
                }
            }
        }
    }
}

void setup()
{
    Serial.begin(9600);  // start serial communication for debugging
    while (!Serial && millis() < 3000)
    {
        // wait up to 3 seconds for the Serial Monitor to connect
    }

    // set the sensor and LED pin modes
    pinMode(TRIG_PIN, OUTPUT);       // TRIG sends the pulse
    pinMode(ECHO_PIN, INPUT);        // ECHO receives the pulse
    pinMode(LED_BATHROOM, OUTPUT);
    pinMode(LED_HALLWAY, OUTPUT);
    setLights(false);                // start with both lights OFF

    randomSeed(analogRead(A0));      // seed the random generator using a floating analog pin

    connectWiFi();                              // connect to WiFi first
    mqtt.setServer(MQTT_BROKER, MQTT_PORT);     // tell the MQTT client which broker to use
    mqtt.setCallback(onMessage);                // register the function to run on incoming messages
    connectMQTT();                              // connect to the broker and subscribe

    Serial.println("System Ready");
}

void loop()
{
    connectWiFi();               // make sure WiFi is still connected
    if (!mqtt.connected())
        connectMQTT();           // reconnect to the broker if the connection dropped
    mqtt.loop();                 // keep the MQTT connection alive and process incoming messages

    // take a reading every SAMPLE_MS without blocking the loop
    if (millis() - lastSample >= SAMPLE_MS)
    {
        lastSample = millis();
        detectGesture();
    }
}