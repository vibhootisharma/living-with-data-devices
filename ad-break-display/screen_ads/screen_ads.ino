/*
  Interaction Tracker - TFT display with ad breaks
  Board:  Arduino Uno + Adafruit 1.8" TFT Shield (ST7735, 128x160)
  Libs:   Adafruit GFX Library, Adafruit ST7735 and ST7789 Library
          (install both from Sketch > Include Library > Manage Libraries)

  Serial input (9600 baud), one line per update from the Python tracker:
      AppName|seconds\n
  e.g.  Figma|92

  Behaviour: shows the activity screen for ACTIVITY_MS, then an "ad break"
  for AD_MS, then repeats.
*/

#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <Adafruit_seesaw.h>
#include <Adafruit_TFTShield18.h>

// The v2 shield controls the TFT backlight and reset through a seesaw chip over I2C
Adafruit_TFTShield18 ss;

// Shield pins
#define TFT_CS  10
#define TFT_DC   8
#define TFT_RST -1   // shield reset is tied to the Arduino reset

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

// ---- timing (change these) ----
const unsigned long ACTIVITY_MS = 10000;  // time on the activity screen
const unsigned long AD_MS       = 4000;   // length of each ad break

// ---- colours (RGB565) ----
#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_GREY    0x8410
#define C_YELLOW  0xFFE0
#define C_MAGENTA 0xF81F
#define C_CYAN    0x07FF
#define C_GREEN   0x07E0
#define C_RED     0xF800

// ---- state ----
char appName[32] = "Waiting...";
unsigned long usageSecs = 0;
bool activityDirty = true;

char lineBuf[48];
uint8_t lineLen = 0;

bool showingAd = false;
unsigned long phaseStart = 0;
uint8_t adIndex = 0;
int lastCountdown = -1;

const uint8_t NAME_CHARS = 13;   // chars that fit at text size 2
uint8_t scrollOffset = 0;
unsigned long lastScroll = 0;

// ------------------------------------------------------------------
void setup() {
  Serial.begin(9600);

  pinMode(4, OUTPUT);          // SD card select: keep it off the shared SPI bus
  digitalWrite(4, HIGH);
  pinMode(13, OUTPUT);

  // Seesaw: backlight off -> reset the TFT -> init screen -> backlight on
  if (!ss.begin()) {
    // seesaw not found: blink the Uno's LED forever so you can tell
    while (1) {
      digitalWrite(13, HIGH); delay(150);
      digitalWrite(13, LOW);  delay(150);
    }
  }
  ss.setBacklight(TFTSHIELD_BACKLIGHT_OFF);
  ss.tftReset();

  tft.initR(INITR_BLACKTAB);   // if colours/edges look off, try INITR_GREENTAB
  tft.setRotation(1);          // landscape 160x128
  ss.setBacklight(TFTSHIELD_BACKLIGHT_ON);
  tft.setTextWrap(false);
  drawActivityFrame();
  phaseStart = millis();
}

void loop() {
  readSerial();
  unsigned long now = millis();

  if (showingAd) {
    int remaining = (int)((AD_MS - (now - phaseStart) + 999) / 1000);
    if (remaining != lastCountdown) {
      lastCountdown = remaining;
      drawAdCountdown(remaining);
    }
    if (now - phaseStart >= AD_MS) {
      showingAd = false;
      drawActivityFrame();
      activityDirty = true;
      phaseStart = now;
    }
  } else {
    if (now - phaseStart >= ACTIVITY_MS) {
      showingAd = true;
      lastCountdown = -1;
      drawAd(adIndex);
      adIndex = (adIndex + 1) % 5;
      phaseStart = now;
      return;
    }
    // scroll long app names
    if (strlen(appName) > NAME_CHARS && now - lastScroll > 350) {
      lastScroll = now;
      scrollOffset++;
      activityDirty = true;
    }
    if (activityDirty) {
      drawActivityValues();
      activityDirty = false;
    }
  }
}

// ------------------------------------------------------------------
// Serial: "AppName|seconds\n"
void readSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (lineLen > 0) {
        lineBuf[lineLen] = '\0';
        parseLine();
        lineLen = 0;
      }
    } else if (lineLen < sizeof(lineBuf) - 1) {
      lineBuf[lineLen++] = c;
    }
  }
}

void parseLine() {
  char *bar = strrchr(lineBuf, '|');
  if (!bar) return;
  *bar = '\0';
  unsigned long secs = strtoul(bar + 1, NULL, 10);

  if (strncmp(appName, lineBuf, sizeof(appName) - 1) != 0) {
    scrollOffset = 0;   // new app, restart scroll
  }
  strncpy(appName, lineBuf, sizeof(appName) - 1);
  appName[sizeof(appName) - 1] = '\0';
  usageSecs = secs;
  activityDirty = true;
}

// ------------------------------------------------------------------
// Activity screen
void drawActivityFrame() {
  tft.fillScreen(C_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(C_GREY);
  tft.setCursor(6, 8);
  tft.print(F("ACTIVE"));
  tft.drawFastHLine(6, 18, 148, C_GREY);
  tft.setCursor(6, 72);
  tft.print(F("USAGE"));
  tft.drawFastHLine(6, 82, 148, C_GREY);
}

void drawActivityValues() {
  // app name (padded / scrolling window of 13 chars)
  char win[NAME_CHARS + 1];
  uint8_t len = strlen(appName);
  uint8_t total = len + 3;
  for (uint8_t i = 0; i < NAME_CHARS; i++) {
    if (len <= NAME_CHARS) {
      win[i] = (i < len) ? appName[i] : ' ';
    } else {
      uint8_t idx = (scrollOffset + i) % total;
      win[i] = (idx < len) ? appName[idx] : ' ';
    }
  }
  win[NAME_CHARS] = '\0';
  tft.setTextSize(2);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.setCursor(6, 30);
  tft.print(win);

  // usage time
  char t[12];
  unsigned long h = usageSecs / 3600UL;
  unsigned long m = (usageSecs % 3600UL) / 60UL;
  unsigned long s = usageSecs % 60UL;
  if (h > 0) snprintf(t, sizeof(t), "%lu:%02lu:%02lu", h, m, s);
  else       snprintf(t, sizeof(t), "%02lu:%02lu", m, s);
  tft.setTextSize(3);
  tft.setTextColor(C_CYAN, C_BLACK);
  tft.setCursor(6, 94);
  tft.print(t);
  tft.print(F("   "));   // clear leftovers when the string shrinks
}

// ------------------------------------------------------------------
// Ad break
uint16_t adBg, adFg;

void drawAd(uint8_t i) {
  const __FlashStringHelper *l1, *l2, *l3, *cta;

  switch (i % 5) {
    case 0:
      adBg = C_YELLOW; adFg = C_BLACK;
      l1 = F("YOUR DATA");   l2 = F("NOW 20% OFF");
      l3 = F("while traces last"); cta = F("SHARE MORE");
      break;
    case 1:
      adBg = C_MAGENTA; adFg = C_WHITE;
      l1 = F("FEELING SEEN?"); l2 = F("BUY PRIVACY");
      l3 = F("from 9.99 a month"); cta = F("GET HIDDEN");
      break;
    case 2:
      adBg = C_CYAN; adFg = C_BLACK;
      l1 = F("STILL HERE?"); l2 = F("WE NOTICED.");
      l3 = F("your attention is the product"); cta = F("KEEP GOING");
      break;
    case 3:
      adBg = C_GREEN; adFg = C_BLACK;
      l1 = F("RENT YOUR OWN"); l2 = F("ATTENTION");
      l3 = F("30 day free trial"); cta = F("START FOCUS");
      break;
    default:
      adBg = C_RED; adFg = C_WHITE;
      l1 = F("ACCEPT ALL"); l2 = F("COOKIES?");
      l3 = F("(there is no reject)"); cta = F("I AGREE");
      break;
  }

  tft.fillScreen(adBg);

  // "AD" tag
  tft.fillRect(4, 4, 24, 14, adFg);
  tft.setTextSize(1);
  tft.setTextColor(adBg, adFg);
  tft.setCursor(10, 8);
  tft.print(F("AD"));

  // headline
  tft.setTextSize(2);
  tft.setTextColor(adFg, adBg);
  tft.setCursor(6, 28);
  tft.print(l1);
  tft.setCursor(6, 48);
  tft.print(l2);

  // small line
  tft.setTextSize(1);
  tft.setCursor(6, 74);
  tft.print(l3);

  // button
  tft.fillRoundRect(20, 92, 120, 28, 6, adFg);
  tft.setTextSize(2);
  tft.setTextColor(adBg, adFg);
  int w = strlen_P((const char *)cta) * 12;
  tft.setCursor(80 - w / 2, 99);
  tft.print(cta);
}

void drawAdCountdown(int secs) {
  tft.fillRect(100, 4, 56, 14, adBg);
  tft.setTextSize(1);
  tft.setTextColor(adFg, adBg);
  tft.setCursor(104, 8);
  tft.print(F("skip "));
  tft.print(secs);
}
