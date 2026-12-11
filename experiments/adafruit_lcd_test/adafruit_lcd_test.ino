#include <LiquidCrystal.h>

const int rs = 12, en = 11, d4 = 5, d5 = 4, d6 = 3, d7 = 2;
LiquidCrystal lcd(rs, en, d4, d5, d6, d7);

void setup() {
  // Set contrast using PWM pin 9 (try values between 70 and 150)
  pinMode(9, OUTPUT);
  analogWrite(9, 100); 

  lcd.begin(16, 2);
  lcd.print("Active: Figma");
}

void loop() {
  lcd.setCursor(0, 1);
  lcd.print("Usage: ");
  lcd.print(millis() / 1000);
  lcd.print("s   ");
  delay(500);
}
