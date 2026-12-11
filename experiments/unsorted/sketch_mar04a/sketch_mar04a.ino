#include <MPR121.h>
#include <Wire.h>

#define numElectrodes 12


void setup() {
  Serial.begin(9600);
  Wire.begin();

  // Setup MPR121
  MPR121.begin(0x5A);
  MPR121.setInterruptPin(4);
  MPR121.setTouchThreshold(50); //0 (most sensitive) to 255 (least sensitive)
  MPR121.setReleaseThreshold(10); //half of TouchThreshold
}

void loop() {
  // Update touch data
  MPR121.updateTouchData();

  // Loop through all electrodes
  for (int i = 0; i < numElectrodes; i++) {
    if (MPR121.getTouchData(i)) {
      Serial.print("Touched point: ");
      Serial.println(i);
    }
  }

  delay(100); // Small delay to reduce serial output frequency
}
