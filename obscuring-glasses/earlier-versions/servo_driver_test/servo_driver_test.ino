#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(0x7F);

void setup() {
  Serial.begin(9600);
  pwm.begin();
  pwm.setPWMFreq(50);
  Serial.println("started");
}

void loop() {
  for (int ch = 0; ch < 16; ch++) pwm.setPWM(ch, 0, 250);
  Serial.println("A");
  delay(1500);
  for (int ch = 0; ch < 16; ch++) pwm.setPWM(ch, 0, 380);
  Serial.println("B");
  delay(1500);
}
