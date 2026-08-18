// define the pins for the LEDs and the pushbutton (configuration)
#define porchLight 2 // porch LED is connected to digital pin 2
#define hallwayLight 3 // hallway LED is connected to digital pin 3
#define buttonPin 4 // pushbutton is connected to digital pin 4

void setup() {
  // set the pushbutton pin as INPUT_PULLUP — does not require an external resistor
  pinMode(buttonPin, INPUT_PULLUP);

  // set both light pins as OUTPUT
  pinMode(porchLight, OUTPUT);
  pinMode(hallwayLight, OUTPUT);
}

// a function to turn the light ON (takes the digital pin as a parametric input)
void turnOnLight(int light) {
  digitalWrite(light, HIGH);
}

// a function to turn the light OFF (takes the digital pin and the delay as parametric inputs)
void turnOffLight(int light, int delayTime) {
  delay(delayTime);
  digitalWrite(light, LOW);
}

void loop() {
  if (digitalRead(buttonPin) == LOW) {
    turnOnLight(porchLight);
    turnOnLight(hallwayLight);

    // wait 30s and turn the porch light OFF
    turnOffLight(porchLight, 30000);

    // wait another 30s (a total of 60s) and turn the hallway light OFF
    turnOffLight(hallwayLight, 30000);
  }
}