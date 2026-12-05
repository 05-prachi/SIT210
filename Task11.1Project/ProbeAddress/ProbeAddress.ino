// prints the unique address of each DS18B20 probe and its live temperature
// upload, open the Serial Monitor (115200)
// warm ONE probe with your fingers to see which is which,
// then paste the addresses into PROBE_A_ADDR and PROBE_B_ADDR in config.h

// include the libraries for the 1-Wire bus and the DS18B20 temperature sensors (libraries)
#include <OneWire.h>
#include <DallasTemperature.h>

// set up the 1-Wire bus and pass it to the temperature library (configuration)
OneWire oneWire(2); // 1-Wire data line is connected to digital pin 2 (same pin as PIN_ONEWIRE)
DallasTemperature sensors(&oneWire); // the library talks to all probes on this bus

// a function to print a probe address as {0x28, 0xFF, ...} (takes the 8-byte address as a parametric input)
void printAddress(DeviceAddress a)
{
    Serial.print("{");
    // go through all 8 bytes of the address
    for (int i = 0; i < 8; i++)
    {
        Serial.print("0x");
        // add a leading zero so every byte is printed with two hex digits
        if (a[i] < 16)
            Serial.print("0");
        Serial.print(a[i], HEX);
        // add a comma between the bytes, but not after the last one
        if (i < 7)
            Serial.print(", ");
    }
    Serial.print("}");
}

void setup()
{
    // start the serial connection at 115200 baud (must match the Serial Monitor)
    Serial.begin(115200);

    // wait up to 3s for the Serial Monitor to open (on boards with native USB), then carry on anyway
    while (!Serial && millis() < 3000)
    {
    }

    // start the sensor library and look for probes on the bus
    sensors.begin();

    // print how many probes were found (should be 2 for probe A and probe B)
    Serial.print("Probes found: ");
    Serial.println(sensors.getDeviceCount());
}

void loop()
{
    // ask all probes on the bus to measure the temperature
    sensors.requestTemperatures();

    DeviceAddress a; // holds the address of the current probe

    // go through every probe that was found
    for (int i = 0; i < sensors.getDeviceCount(); i++)
    {
        // read the address of probe number i, and skip it if the read fails
        if (!sensors.getAddress(a, i))
            continue;

        // print the probe number, its address and its temperature in C (2 decimal places)
        Serial.print("Probe ");
        Serial.print(i);
        Serial.print("  ");
        printAddress(a);
        Serial.print("  ");
        Serial.print(sensors.getTempC(a), 2);
        Serial.println(" C");
    }

    // print an empty line to separate each round of readings
    Serial.println();

    // wait 1.5s before the next round of readings
    delay(1500);
}
