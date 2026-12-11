#include <MPR121.h>
#include <Wire.h>

int led = 13;

int brightness;
int far = 780;
int veryClose = 450;

void setup() {
  Serial.begin(9600);
  Wire.begin();

  pinMode(led, OUTPUT);

  // Initialize MPR121
  MPR121.begin(0x5A); // Default I2C address
  MPR121.setTouchThreshold(20);
  MPR121.setReleaseThreshold(20);
}

void loop() {
  // Update sensor readings
  MPR121.updateTouchData();
  MPR121.updateFilteredData();

  // Print filtered data for electrode 11
  int proximity = MPR121.getFilteredData(11);
  Serial.print("Proximity[11]: ");
  //Serial.println(proximity);

  if(proximity > far && proximity < veryClose){ //if out of range

    digitalWrite(led, LOW);
  }

  else{

    brightness = map(proximity, veryClose,  far, 0, 255);
    Serial.println(brightness);
    analogWrite(led, brightness);
  }


  delay(100); // Adjust for readability
}
