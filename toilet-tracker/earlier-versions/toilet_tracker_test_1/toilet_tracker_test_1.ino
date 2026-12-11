// TOILET TRACKER - test sketch (no reset button)
// Uno + Joy-IT 1.3" OLED (SH1106, SPI via level shifter)
// + SS411A Hall sensor + 2 copper tape flush pads
// Libraries: U8g2, ADCTouch
//
// WIRING
// Hall SS411A (printed face towards you, legs down):
//   left -> 5V, middle -> GND, right -> D2
// OLED VCC -> 3.3V, GND -> GND
// OLED through level shifter: CLK->D10, MOSI->D6, CS->D8, DC->D7, RES->D9
// Copper tape: big flush -> A0, small flush -> A1
//
// SERIAL MONITOR (9600): type n = new roll, x = reset all

#include <U8g2lib.h>
#include <ADCTouch.h>
#include <EEPROM.h>

U8G2_SH1106_128X64_NONAME_1_4W_SW_SPI oled(U8G2_R0,
  /* clock=*/ 10, /* data=*/ 6, /* cs=*/ 8, /* dc=*/ 7, /* reset=*/ 9);

const byte HALL_PIN  = 2;
const byte BIG_PAD   = A0;
const byte SMALL_PAD = A1;

// ---------- measure your own roll + cistern ----------
const float SHEET_CM    = 11.0;   // length of one sheet
const float CORE_CM     = 4.5;    // cardboard tube diameter
const float FULL_CM     = 11.5;   // new roll diameter
const float SHEETS_ROLL = 200.0;  // number on the pack
const int   MAGNETS     = 4;      // magnets in hub, alternating faces
const float BIG_L       = 6.0;    // litres per big flush
const float SMALL_L     = 4.0;    // litres per small flush

// ---------- tuning ----------
const bool USE_PADS        = true;   // set false until copper tape is wired
const int  TOUCH_THRESHOLD = 40;     // raise if pads trigger on their own
const bool DEBUG_TOUCH     = true;   // prints pad readings to Serial Monitor
const unsigned long PULL_END_MS      = 2000;
const unsigned long FLUSH_LOCKOUT_MS = 5000;

// ---------- saved data (survives unplugging) ----------
struct Saved {
  byte  magic;
  float remaining;
  unsigned int pulls;
  unsigned int bigFlushes;
  unsigned int smallFlushes;
};
Saved data;
const byte MAGIC = 42;   // change to 43 and re-upload to wipe everything

volatile unsigned int pulses = 0;
volatile unsigned long lastPulseMs = 0;

float pullSheets = 0;
bool  pulling = false;
float refBig = 0, refSmall = 0;
unsigned long lastFlushMs = 0;
const char* msg = "";
unsigned long msgUntil = 0;
bool redraw = true;
unsigned long lastDebug = 0;

void onMagnet() {
  unsigned long now = millis();
  if (now - lastPulseMs > 15) {
    pulses++;
    lastPulseMs = now;
  }
}

float sheetsPerTurn() {
  float fraction = data.remaining / SHEETS_ROLL;
  if (fraction < 0) fraction = 0;
  float d = sqrt(CORE_CM * CORE_CM + (FULL_CM * FULL_CM - CORE_CM * CORE_CM) * fraction);
  return 3.1416 * d / SHEET_CM;
}

void save() {
  EEPROM.put(0, data);
}

void showMsg(const char* m) {
  msg = m;
  msgUntil = millis() + 1500;
  redraw = true;
}

void newRoll() {
  data.remaining = SHEETS_ROLL;
  save();
  showMsg("NEW ROLL");
  Serial.println(F("New roll"));
}

void resetAll() {
  data.remaining = SHEETS_ROLL;
  data.pulls = 0;
  data.bigFlushes = 0;
  data.smallFlushes = 0;
  pullSheets = 0;
  save();
  showMsg("ALL RESET");
  Serial.println(F("All counts reset"));
}

void drawScreen() {
  char a[8], b[8], c[12], d[10];
  float water = data.bigFlushes * BIG_L + data.smallFlushes * SMALL_L;
  sprintf(a, "+%d", (int)(pullSheets + 0.5));
  sprintf(b, "%d", (int)(data.remaining + 0.5));
  sprintf(c, "%u/%u", data.bigFlushes, data.smallFlushes);
  sprintf(d, "%dL", (int)(water + 0.5));

  oled.firstPage();
  do {
    if (msgUntil) {
      oled.setFont(u8g2_font_helvB12_tr);
      int w = oled.getStrWidth(msg);
      oled.drawFrame(0, 0, 128, 64);
      oled.drawStr((128 - w) / 2, 38, msg);
    } else {
      oled.setFont(u8g2_font_5x7_tr);
      oled.drawStr(0, 7, "LAST PULL");
      oled.drawStr(68, 7, "ON ROLL");
      oled.drawHLine(0, 31, 128);
      oled.drawStr(0, 41, "FLUSH B/S");
      oled.drawStr(68, 41, "WATER");

      oled.setFont(u8g2_font_helvB12_tr);
      oled.drawStr(0, 25, a);
      oled.drawStr(68, 25, b);
      oled.drawStr(0, 59, c);
      oled.drawStr(68, 59, d);
    }
  } while (oled.nextPage());
}

void setup() {
  Serial.begin(9600);
  pinMode(HALL_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(HALL_PIN), onMagnet, CHANGE);
  oled.begin();

  EEPROM.get(0, data);
  if (data.magic != MAGIC) {
    data.magic = MAGIC;
    data.remaining = SHEETS_ROLL;
    data.pulls = 0;
    data.bigFlushes = 0;
    data.smallFlushes = 0;
    save();
  }

  if (USE_PADS) {
    // calibrate pads - don't touch them during this
    showMsg("CALIBRATING");
    drawScreen();
    refBig   = ADCTouch.read(BIG_PAD, 500);
    refSmall = ADCTouch.read(SMALL_PAD, 500);
  }
  showMsg("READY");
  Serial.print(F("Ready. Sheets left: "));
  Serial.println(data.remaining, 0);
}

void loop() {
  // ----- paper -----
  noInterrupts();
  unsigned int p = pulses;
  pulses = 0;
  unsigned long last = lastPulseMs;
  interrupts();

  for (unsigned int i = 0; i < p; i++) {
    if (!pulling) {
      pulling = true;
      pullSheets = 0;
    }
    float s = sheetsPerTurn() / MAGNETS;
    pullSheets += s;
    data.remaining -= s;
    if (data.remaining < 0) data.remaining = 0;
    redraw = true;
  }

  if (pulling && millis() - last > PULL_END_MS) {
    pulling = false;
    data.pulls++;
    save();
    Serial.print(F("Pull: +"));
    Serial.print(pullSheets, 1);
    Serial.print(F(" sheets | left: "));
    Serial.println(data.remaining, 0);
  }

  // ----- flush pads -----
  if (USE_PADS) {
    int big   = ADCTouch.read(BIG_PAD, 50) - refBig;
    int small = ADCTouch.read(SMALL_PAD, 50) - refSmall;

    // slowly follow drift when not touched
    if (big < TOUCH_THRESHOLD / 2)   refBig   += big * 0.02;
    if (small < TOUCH_THRESHOLD / 2) refSmall += small * 0.02;

    if (DEBUG_TOUCH && millis() - lastDebug > 300) {
      lastDebug = millis();
      Serial.print(F("big pad: "));
      Serial.print(big);
      Serial.print(F("   small pad: "));
      Serial.println(small);
    }

    if (millis() - lastFlushMs > FLUSH_LOCKOUT_MS) {
      if (big > TOUCH_THRESHOLD || small > TOUCH_THRESHOLD) {
        if (big >= small) {
          data.bigFlushes++;
          showMsg("BIG FLUSH");
        } else {
          data.smallFlushes++;
          showMsg("SMALL FLUSH");
        }
        lastFlushMs = millis();
        save();
      }
    }
  }

  // ----- Serial Monitor commands -----
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'n') newRoll();
    if (c == 'x') resetAll();
  }

  // ----- screen -----
  if (msgUntil && millis() > msgUntil) {
    msgUntil = 0;
    redraw = true;
  }
  if (redraw) {
    drawScreen();
    redraw = false;
  }
}
