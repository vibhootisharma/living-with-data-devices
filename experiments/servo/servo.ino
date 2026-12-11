#include <Servo.h>

Servo myservo;

int pot = A0; // pot means potentiometer
int potValue;
int pos = 0;

void setup() {
  myservo.attach(9);
  myservo.write(5);
  //delay(1000);
  //myservo.write(90);
}

void loop() {
  potValue = analogRead(pot);
  pos = map(potValue, 0, 1023, 5, 175);
  myservo.write(pos);
  delay(1);
}
