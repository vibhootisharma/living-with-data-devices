#include <Adafruit_SSD1306.h>
#include <splash.h>

#include <Adafruit_GrayOLED.h>
#include <gfxfont.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SPITFT.h>
#include <Adafruit_SPITFT_Macros.h>

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

// SPI pins for SSD1306
#define OLED_DC     9
#define OLED_CS     8
#define OLED_RESET  10

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &SPI, OLED_DC, OLED_RESET, OLED_CS);

// Antenna and buzzer
#define PIN_ANTENNA A0
#define PIN_BUZZER  12

int baseline = 0;

void setup() {
  pinMode(PIN_ANTENNA, INPUT);
  pinMode(PIN_BUZZER, OUTPUT);

  Serial.begin(9600);

  if(!display.begin(SSD1306_SWITCHCAPVCC)) {
    Serial.println(F("SSD1306 allocation failed"));
    for(;;);
  }

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(15, 25);
  display.println("EMF Scanner Ready");
  display.display();
  delay(1000);

  long total = 0;
  for (int i = 0; i < 100; i++) {
    total += analogRead(PIN_ANTENNA);
    delay(10);
  }
  baseline = total / 100;
}

void loop() {
  int value = analogRead(PIN_ANTENNA);
  int intensity = abs(value - baseline);

  Serial.println(intensity);

  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("EMF Scanner");
  display.setTextSize(2);
  display.setCursor(0, 20);
  display.print("Value: ");
  display.println(intensity);
  display.display();

  if (intensity > 50) {
    tone(PIN_BUZZER, 600);
  } else {
    noTone(PIN_BUZZER);
  }

  delay(100);
}
