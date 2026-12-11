#include <SoftwareSerial.h>

SoftwareSerial mp3(10, 11);

const int sensorPin = A0;
const int threshold = 370;
bool wasBright = false;

void playTrack(int n) {
  mp3.write('t');
  mp3.write(n);
}

void setup() {
  Serial.begin(9600);
  mp3.begin(38400);
  delay(1000);
  mp3.write('v');
  mp3.write(20);
}

void loop() {
  int light = analogRead(sensorPin);
  bool isBright = light > threshold;
  if (isBright && !wasBright) {
    playTrack(1);
  }
  wasBright = isBright;

  if (Serial.available()) {
    char c = Serial.read();
    if (c >= '1' && c <= '9') {
      playTrack(c - '0');
    }
  }

  delay(50);
}
