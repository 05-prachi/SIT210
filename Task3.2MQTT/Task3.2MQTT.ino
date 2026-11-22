#include <WiFiNINA.h>
#include <PubSubClient.h>
#include "arduino_secrets.h" // defines SECRET_SSID and SECRET_PASS

const int TRIG_PIN = 2;
const int ECHO_PIN = 3;
const int LED_BATHROOM = 4;
const int LED_HALLWAY = 5;

const char *MQTT_BROKER = "broker.emqx.io";
const int MQTT_PORT = 1883;
const char *TOPIC_WAVE = "ES/Prachi/Wave";
const char *TOPIC_PAT = "ES/Prachi/Pat";
const char *MY_NAME = "Prachi"; // message published on each gesture

// wave: hand passes through the sensor's view, staying between PAT_MAX_CM and WAVE_MAX_CM.
// pat:  hand comes close to the sensor (within PAT_MAX_CM) and then moves away.
const float PAT_MAX_CM = 10.0;
const float WAVE_MAX_CM = 30.0;
const unsigned long SAMPLE_MS = 50;        // time between distance readings
const unsigned long MIN_GESTURE_MS = 100;  // shorter than this is treated as noise
const unsigned long MAX_GESTURE_MS = 2000; // longer than this is a held hand, ignored
const unsigned long COOLDOWN_MS = 1500;    // minimum time between gestures
const bool DEBUG_DISTANCE = false;         // set true to print every reading

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

bool handPresent = false;
int missCount = 0;
float minDistance = 0;
unsigned long handStart = 0;
unsigned long lastGesture = 0;
unsigned long lastSample = 0;

void setLights(bool on)
{
    digitalWrite(LED_BATHROOM, on ? HIGH : LOW);
    digitalWrite(LED_HALLWAY, on ? HIGH : LOW);
}

// returns distance in cm, or -1 if no echo was received
float readDistanceCm()
{
    digitalWrite(TRIG_PIN, LOW);
    delayMicroseconds(2);
    digitalWrite(TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PIN, LOW);

    unsigned long duration = pulseIn(ECHO_PIN, HIGH, 12000); // ~2m timeout
    if (duration == 0)
        return -1;
    return duration * 0.0343 / 2.0;
}

const char *wifiStatusName(int s)
{
    switch (s)
    {
    case WL_IDLE_STATUS:
        return "IDLE";
    case WL_NO_SSID_AVAIL:
        return "NO_SSID_AVAIL";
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

void connectWiFi()
{
    if (WiFi.status() == WL_CONNECTED)
        return;

    Serial.println("Connecting to WiFi");
    int status = WL_IDLE_STATUS;

    while (status != WL_CONNECTED)
    {
        status = WiFi.begin(SECRET_SSID, SECRET_PASS);
        Serial.print("WiFi status code: ");
        Serial.print(status);
        Serial.print(" (");
        Serial.print(wifiStatusName(status));
        Serial.println(")");
        if (status != WL_CONNECTED)
            delay(3000);
    }

    Serial.print("WiFi connected, IP: ");
    Serial.println(WiFi.localIP());
}

void connectMQTT()
{
    while (!mqtt.connected())
    {
        Serial.print("Connecting to MQTT broker...");
        String clientId = "nano33-" + String(random(0xffff), HEX);

        if (mqtt.connect(clientId.c_str()))
        {
            Serial.println("connected");
            mqtt.subscribe(TOPIC_WAVE);
            mqtt.subscribe(TOPIC_PAT);
            Serial.print("Subscribed to ");
            Serial.print(TOPIC_WAVE);
            Serial.print(" and ");
            Serial.println(TOPIC_PAT);
        }
        else
        {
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
    String message;
    for (unsigned int i = 0; i < length; i++)
        message += (char)payload[i];

    Serial.print("Message on ");
    Serial.print(topic);
    Serial.print(": ");
    Serial.println(message);

    if (strcmp(topic, TOPIC_WAVE) == 0)
    {
        setLights(true);
        Serial.println("Wave -- Lights ON");
    }
    else if (strcmp(topic, TOPIC_PAT) == 0)
    {
        setLights(false);
        Serial.println("Pat -- Lights OFF");
    }
}

// classifies a gesture once the hand leaves the sensor's view
void detectGesture()
{
    float d = readDistanceCm();
    if (DEBUG_DISTANCE)
        Serial.println(d);

    bool present = (d > 0 && d <= WAVE_MAX_CM);

    if (present)
    {
        missCount = 0;
        if (!handPresent)
        {
            handPresent = true;
            handStart = millis();
            minDistance = d;
        }
        else if (d < minDistance)
        {
            minDistance = d;
        }
    }
    else if (handPresent)
    {
        missCount++;
        if (missCount >= 2) // hand has left the view
        {
            handPresent = false;
            missCount = 0;

            unsigned long duration = millis() - handStart;
            bool validTime = duration >= MIN_GESTURE_MS && duration <= MAX_GESTURE_MS;
            bool cooledDown = millis() - lastGesture >= COOLDOWN_MS;

            if (validTime && cooledDown)
            {
                lastGesture = millis();
                if (minDistance <= PAT_MAX_CM)
                {
                    Serial.println("Pat detected -- publishing");
                    mqtt.publish(TOPIC_PAT, MY_NAME);
                }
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
    Serial.begin(9600);
    while (!Serial && millis() < 3000)
    {
    }

    pinMode(TRIG_PIN, OUTPUT);
    pinMode(ECHO_PIN, INPUT);
    pinMode(LED_BATHROOM, OUTPUT);
    pinMode(LED_HALLWAY, OUTPUT);
    setLights(false);

    randomSeed(analogRead(A0));

    connectWiFi();
    mqtt.setServer(MQTT_BROKER, MQTT_PORT);
    mqtt.setCallback(onMessage);
    connectMQTT();

    Serial.println("System Ready");
}

void loop()
{
    connectWiFi();
    if (!mqtt.connected())
        connectMQTT();
    mqtt.loop();

    if (millis() - lastSample >= SAMPLE_MS)
    {
        lastSample = millis();
        detectGesture();
    }
}