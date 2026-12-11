int pot = A1; // pot means potentiometer
int potValue;


void setup() {
  Serial.begin(9600);
}

void loop() {
  potValue = analogRead(pot);
  Serial.println(potValue);
  delay(100);

}
