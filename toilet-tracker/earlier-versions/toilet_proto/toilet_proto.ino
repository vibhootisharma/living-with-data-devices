/*
  Toilet Tracker - TFT display
  Board:  Arduino Uno + Adafruit 1.8" TFT Shield v2 (ST7735, seesaw backlight)
  Libs:   Adafruit GFX, Adafruit ST7735 and ST7789, Adafruit seesaw

  Loop:   DATA (tp + water)  ->  SPINNING TOILET  ->  one card  ->  repeat
  Cards (in order): tp ad, water bill, Boots, Luis, menstrual ad, Veronika,
                    landlord, late for work, Lidl, tp ad 2

  Serial input (9600 baud), one line per update:
      sheets,litres,billPence\n
  e.g.  42,118,1735     ->  42 sheets, 118 litres today, bill 17.35

  With no serial data the sketch runs a demo with made-up numbers.
*/

#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <math.h>
#include <Adafruit_seesaw.h>
#include <Adafruit_TFTShield18.h>

Adafruit_TFTShield18 ss;

#define TFT_CS  10
#define TFT_DC   8
#define TFT_RST -1
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

typedef const __FlashStringHelper *FS;

// ---- timing (change these) ----
const unsigned long DATA_MS = 10000;  // data screen
const unsigned long SPIN_MS = 3000;   // spinning toilet
const unsigned long CARD_MS = 5000;   // each ad / message card

// ---- colours (RGB565) ----
#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_GREY    0x8410
#define C_YELLOW  0xFFE0
#define C_MAGENTA 0xF81F
#define C_CYAN    0x07FF
#define C_GREEN   0x07E0
#define C_RED     0xF800
#define C_BLUE    0x001F
#define C_NAVY    0x0010
#define C_PINK    0xFBD5
#define C_TEAL    0x0410
#define C_WATER   0x551F
#define C_ORANGE  0xFD20

// ---- data ----
int  sheetsToday = 0;
int  litresToday = 0;
long billPence   = 1500;
bool dataDirty   = true;
bool haveSerial  = false;
unsigned long lastDemo = 0;

char lineBuf[40];
uint8_t lineLen = 0;

// ---- state machine ----
enum State { ST_DATA, ST_SPIN, ST_CARD };
State state = ST_DATA;
unsigned long phaseStart = 0;
uint8_t cardIndex = 0;
const uint8_t NUM_CARDS = 10;

float spinAngle = 0;
unsigned long lastFrame = 0;

// ------------------------------------------------------------------
void setup() {
  Serial.begin(9600);
  pinMode(4, OUTPUT);          // SD card select: keep it off the shared SPI bus
  digitalWrite(4, HIGH);
  pinMode(13, OUTPUT);

  if (!ss.begin()) {           // seesaw not found: blink the Uno LED forever
    while (1) {
      digitalWrite(13, HIGH); delay(150);
      digitalWrite(13, LOW);  delay(150);
    }
  }
  ss.setBacklight(TFTSHIELD_BACKLIGHT_OFF);
  ss.tftReset();
  tft.initR(INITR_BLACKTAB);   // if colours/edges look off, try INITR_GREENTAB
  tft.setRotation(1);          // landscape 160x128
  tft.setTextWrap(false);
  ss.setBacklight(TFTSHIELD_BACKLIGHT_ON);

  randomSeed(analogRead(A0));
  enterState(ST_DATA);
}

void loop() {
  readSerial();
  unsigned long now = millis();

  // demo numbers until the real tracker connects
  if (!haveSerial && now - lastDemo > 2000) {
    lastDemo = now;
    sheetsToday += random(0, 4);
    litresToday += random(0, 7);
    billPence = 1500 + (long)litresToday * 3;
    dataDirty = true;
  }

  switch (state) {
    case ST_DATA:
      if (dataDirty) { drawDataValues(); dataDirty = false; }
      if (now - phaseStart >= DATA_MS) enterState(ST_SPIN);
      break;

    case ST_SPIN:
      if (now - lastFrame >= 60) {
        lastFrame = now;
        spinAngle += 0.4;
        if (spinAngle > 6.2832) spinAngle -= 6.2832;
        drawToilet(spinAngle);
      }
      if (now - phaseStart >= SPIN_MS) enterState(ST_CARD);
      break;

    case ST_CARD:
      if (now - phaseStart >= CARD_MS) {
        cardIndex = (cardIndex + 1) % NUM_CARDS;
        enterState(ST_DATA);
      }
      break;
  }
}

void enterState(State s) {
  state = s;
  phaseStart = millis();
  if (s == ST_DATA) {
    drawDataFrame();
    dataDirty = true;
  } else if (s == ST_SPIN) {
    tft.fillScreen(C_TEAL);
    tft.setTextSize(1);
    tft.setTextColor(C_WHITE, C_TEAL);
    tft.setCursor(44, 8);
    tft.print(F("LOADING..."));
    tft.setCursor(34, 116);
    tft.print(F("flushing data"));
  } else {
    drawCard(cardIndex);
  }
}

// ------------------------------------------------------------------
// Serial: "sheets,litres,billPence\n"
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
  char *e;
  long a = strtol(lineBuf, &e, 10);
  if (*e != ',') return;
  long b = strtol(e + 1, &e, 10);
  if (*e != ',') return;
  long p = strtol(e + 1, &e, 10);
  sheetsToday = (int)a;
  litresToday = (int)b;
  billPence = p;
  haveSerial = true;
  dataDirty = true;
}

// ------------------------------------------------------------------
// DATA screen
void drawDataFrame() {
  tft.fillScreen(C_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(C_GREY);
  tft.setCursor(6, 6);
  tft.print(F("TOILET TRACKER"));
  tft.drawFastHLine(6, 18, 148, C_GREY);
  tft.setCursor(6, 28);
  tft.print(F("TOILET PAPER USED"));
  tft.setCursor(6, 72);
  tft.print(F("WATER USED"));
}

void drawDataValues() {
  char t[10];
  tft.setTextSize(3);
  tft.setTextColor(C_CYAN, C_BLACK);
  tft.setCursor(6, 40);
  snprintf(t, sizeof(t), "%d", sheetsToday);
  tft.print(t);
  tft.setTextSize(1);
  tft.setTextColor(C_GREY, C_BLACK);
  tft.print(F(" sheets    "));

  tft.setTextSize(3);
  tft.setTextColor(C_GREEN, C_BLACK);
  tft.setCursor(6, 84);
  snprintf(t, sizeof(t), "%d", litresToday);
  tft.print(t);
  tft.setTextSize(1);
  tft.setTextColor(C_GREY, C_BLACK);
  tft.print(F(" litres    "));
}

// ------------------------------------------------------------------
// Spinning toilet (fake 3D turntable)
void fillEll(int cx, int cy, int rx, int ry, uint16_t col) {
  for (int dy = -ry; dy <= ry; dy++) {
    float k = 1.0 - ((float)dy * dy) / ((float)ry * ry);
    int dx = (int)(rx * sqrt(k) + 0.5);
    tft.drawFastHLine(cx - dx, cy + dy, 2 * dx + 1, col);
  }
}

void box(int x, int y, int w, int h) {
  tft.fillRect(x, y, w, h, C_GREY);
  tft.fillRect(x + 1, y + 1, w - 2, h - 2, C_WHITE);
}

void drawToilet(float a) {
  float s = sin(a), c = cos(a);
  const int cx = 80, base = 108;

  tft.fillRect(48, 36, 64, 76, C_TEAL);   // clear only the toilet area

  // pedestal
  box(cx - 10 + (int)(2 * s), base - 10, 20, 10);

  // bowl
  int hw = (int)sqrt((13 * c) * (13 * c) + (17 * s) * (17 * s));
  int xb = cx + (int)(4 * s);
  // tank (behind the bowl when c > 0)
  int xt = cx - (int)(15 * s);
  int thw = (int)(17 * fabs(c) + 6 * fabs(s));

  if (c > 0) {
    box(xt - thw, base - 68, 2 * thw, 32);
    tft.drawFastHLine(xt - thw, base - 64, 2 * thw, C_GREY);
    box(xb - hw, base - 34, 2 * hw, 26);
    fillEll(xb, base - 34, hw + 1, 8, C_GREY);
    fillEll(xb, base - 34, hw, 7, C_WHITE);
    fillEll(xb, base - 34, hw * 7 / 10, 4, C_WATER);
  } else {
    box(xb - hw, base - 34, 2 * hw, 26);
    fillEll(xb, base - 34, hw + 1, 8, C_GREY);
    fillEll(xb, base - 34, hw, 7, C_WHITE);
    fillEll(xb, base - 34, hw * 7 / 10, 4, C_WATER);
    box(xt - thw, base - 68, 2 * thw, 32);
    tft.drawFastHLine(xt - thw, base - 64, 2 * thw, C_GREY);
  }
}

// ------------------------------------------------------------------
// Cards
void drawCard(uint8_t i) {
  switch (i) {
    case 0:
      drawAd(C_WHITE, C_BLUE, F("RUNNING LOW?"), F("12 FOR 4.99"),
             F("soft. strong. discreet."), F("BUY NOW"));
      break;
    case 1:
      drawBill();
      break;
    case 2:
      drawAd(C_NAVY, C_WHITE, F("PERIOD POOP?"), F("BOOTS HAS"),
             F("you covered. 3 for 2 pads"), F("SHOP BOOTS"));
      break;
    case 3:
      drawNotice(C_YELLOW, C_BLACK, F("FRIEND ALERT"),
                 F("Luis had a really bad"), F("bowel movement today."),
                 F("BE NICE."), 3, 62, F("- love, your toilet"));
      break;
    case 4:
      drawAd(C_PINK, C_BLACK, F("FLOW WITH IT"), F("PADS & CUPS"),
             F("discreet delivery monthly"), F("SUBSCRIBE"));
      break;
    case 5:
      drawNotice(C_MAGENTA, C_WHITE, F("SNACK ALERT"),
                 F("Veronika is on her"), F("period. Bring her"),
                 F("CANDY."), 3, 62, F("- love, your toilet"));
      break;
    case 6:
      drawNotice(C_RED, C_WHITE, F("MESSAGE FROM LANDLORD"),
                 F("Your water use is way up."), F("Rent may go up too."),
                 F("FLUSH LESS."), 2, 68, F("- Landlord"));
      break;
    case 7:
      drawNotice(C_ORANGE, C_BLACK, F("REMINDER"),
                 F("You're running late for"), F("work. Hurry up."),
                 F("LATE!"), 3, 62, F("- love, your toilet"));
      break;
    case 8:
      drawNotice(C_BLUE, C_YELLOW, F("GUT CHECK"),
                 F("Looks a bit constipated."), F("Get lettuce or fibre from"),
                 F("LIDL."), 3, 62, F("- love, your toilet"));
      break;
    default:
      drawAd(C_GREEN, C_BLACK, F("WIPE LESS?"), F("NOT LIKELY."),
             F("extra thick. extra rolls."), F("STOCK UP"));
      break;
  }
}

void drawAd(uint16_t bg, uint16_t fg, FS l1, FS l2, FS l3, FS cta) {
  tft.fillScreen(bg);

  tft.fillRect(4, 4, 24, 14, fg);          // "AD" tag
  tft.setTextSize(1);
  tft.setTextColor(bg, fg);
  tft.setCursor(10, 8);
  tft.print(F("AD"));

  tft.setTextSize(2);
  tft.setTextColor(fg, bg);
  tft.setCursor(6, 28);
  tft.print(l1);
  tft.setCursor(6, 48);
  tft.print(l2);

  tft.setTextSize(1);
  tft.setCursor(6, 74);
  tft.print(l3);

  tft.fillRoundRect(8, 92, 144, 28, 6, fg);
  tft.setTextSize(2);
  tft.setTextColor(bg, fg);
  int w = strlen_P((const char *)cta) * 12;
  tft.setCursor(80 - w / 2, 99);
  tft.print(cta);
}

void drawNotice(uint16_t bg, uint16_t fg, FS header, FS s1, FS s2,
                FS big, uint8_t bigSize, int bigY, FS footer) {
  tft.fillScreen(bg);

  tft.fillRect(0, 0, 160, 16, fg);          // header band
  tft.setTextSize(1);
  tft.setTextColor(bg, fg);
  tft.setCursor(6, 4);
  tft.print(header);

  tft.setTextColor(fg, bg);
  tft.setCursor(6, 26);
  tft.print(s1);
  if (s2) {
    tft.setCursor(6, 36);
    tft.print(s2);
  }

  tft.setTextSize(bigSize);
  int w = strlen_P((const char *)big) * 6 * bigSize;
  tft.setCursor((160 - w) / 2, bigY);
  tft.print(big);

  tft.setTextSize(1);
  tft.setCursor(6, 114);
  tft.print(footer);
}

void drawBill() {
  tft.fillScreen(C_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(C_GREY, C_BLACK);
  tft.setCursor(6, 8);
  tft.print(F("WATER BILL THIS MONTH"));

  char t[14];
  t[0] = (char)156;   // pound sign in the GFX font
  snprintf(t + 1, sizeof(t) - 1, "%ld.%02ld", billPence / 100, billPence % 100);
  uint8_t size = (strlen(t) > 6) ? 3 : 4;
  int w = strlen(t) * 6 * size;
  tft.setTextSize(size);
  tft.setTextColor(C_YELLOW, C_BLACK);
  tft.setCursor((160 - w) / 2, 40);
  tft.print(t);

  tft.setTextSize(1);
  tft.setTextColor(C_GREY, C_BLACK);
  tft.setCursor(6, 88);
  tft.print(F("and counting."));

  char u[24];
  snprintf(u, sizeof(u), "%d litres today", litresToday);
  tft.setCursor(6, 112);
  tft.print(u);
}
