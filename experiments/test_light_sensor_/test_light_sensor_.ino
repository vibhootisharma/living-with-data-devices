const int sensorPin = A0;
const int threshold = 370;
bool wasBright = false;

void setup() {
  Serial.begin(9600);
  pinMode(LED_BUILTIN, OUTPUT);
}

void loop() {
  int light = analogRead(sensorPin);
  bool isBright = light > threshold;

  digitalWrite(LED_BUILTIN, isBright);

  if (isBright && !wasBright) {
    Serial.println("LIGHT ON: play sound here");
  }
  wasBright = isBright;

  Serial.println(light);
  delay(200);
}
