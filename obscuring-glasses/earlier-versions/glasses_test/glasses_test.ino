#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(0x7F);

const int LEFT_CH = 8;      // header labelled 9
const int RIGHT_CH = 10;    // header labelled 11
const int SERVOMIN = 150;
const int SERVOMAX = 600;

// left:  5 = up, 90 = down
// right: 90 = up, 5 = down
const int LEFT_UP = 5,   LEFT_DOWN = 90;
const int RIGHT_UP = 90, RIGHT_DOWN = 5;

const int TRAVEL = 85;      // degrees of movement; lower this if a servo strains at the end

int t = 0;                  // 0 = up, TRAVEL = down
int targetT = 0;
unsigned long lastHeard = 0;

void setServo(int ch, int angle) {
  int pulse = map(angle, 0, 180, SERVOMIN, SERVOMAX);
  pwm.setPWM(ch, 0, pulse);
}

void applyT() {
  // each servo moves toward its own "down" angle in step with the other
  int l = LEFT_UP  + (LEFT_DOWN  - LEFT_UP)  * t / TRAVEL;
  int r = RIGHT_UP + (RIGHT_DOWN - RIGHT_UP) * t / TRAVEL;
  setServo(LEFT_CH, l);
  setServo(RIGHT_CH, r);
}

void setup() {
  Serial.begin(9600);
  pwm.begin();
  pwm.setPWMFreq(50);
  delay(10);
  applyT();                 // start raised
  lastHeard = millis();
  Serial.println("started");
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'W') { targetT = 0;      Serial.println("up"); }
    if (c == 'N') { targetT = TRAVEL; Serial.println("down"); }
    if (c == 'W' || c == 'N') lastHeard = millis();
  }

  // fail-safe: lift the flaps if the signal goes quiet
  if (millis() - lastHeard > 5000) targetT = 0;

  if (t != targetT) {
    t += (targetT > t) ? 1 : -1;
    applyT();
    delay(15);
  }
}
