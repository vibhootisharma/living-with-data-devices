// TOILET TRACKER - copper strip spin counter + OLED
// Uno + Joy-IT 1.3" OLED (SH1106, hardware SPI via level shifter)
// + 4 copper strips inside the roll, copper band on the holder -> A0
// Libraries: U8g2, ADCTouch
//
// WIRING
// OLED VCC -> 3.3V, GND -> GND
// OLED through level shifter: SCL/CLK->D13, SDA/MOSI->D11, RST->D4, DC->D5, CS->D6
// Holder copper band -> A0
//
// SERIAL MONITOR (115200): s = print summary, x = reset all totals
//
// SCREEN
//   SESSION SHEETS | SESSION WIPES      (current session, or the last one)
//   ---------------+--------------
//   SESSIONS       | TOTAL SHEETS       (since the last reset, survives unplugging)

#include <U8g2lib.h>
#include <ADCTouch.h>
#include <EEPROM.h>

// hardware SPI: clock is always D13, data is always D11
U8G2_SH1106_128X64_NONAME_1_4W_HW_SPI oled(U8G2_R0,
  /* cs=*/ 6, /* dc=*/ 5, /* reset=*/ 4);

#define TOUCHPIN A0
#define RESOLUTION 100
#define WINDOW 80                 // readings to remember for the local floor

// ---------- strip detection ----------
const int BUMP_ON   = 5;          // counts above floor = strip touching
const int BUMP_OFF  = 2;          // back below this = strip has left
const int MAX_BUMP  = 60;         // longer contacts are hands, not strips
const int STRIPS    = 4;          // copper strips in the roll (90° apart)

// ---------- paper and usage ----------
const float SHEETS_PER_SPIN = 8.0 / 3.0;        // measured: 3 spins = 8 sheets
const unsigned long WIPE_PAUSE_MS   = 3000;     // rest longer than this = next wipe
const unsigned long SESSION_GAP_MS  = 120000;   // rest longer than this = session over
const unsigned long REDRAW_EVERY_MS = 300;      // limit screen updates

// ---------- saved data (survives unplugging) ----------
struct Saved {
  byte magic;
  unsigned int sessions;          // sessions since last reset
  long totalQuarters;             // 90° turns since last reset
};
Saved data;
const byte MAGIC = 43;            // change and re-upload to wipe everything

// ---------- runtime state ----------
int history[WINDOW];
int idx = 0;
float baseline = 0;
bool inBump = false;
int bumpLength = 0;
long rejected = 0;

bool sessionActive = false;
long sessionQuarters = 0;         // 90° turns in the current / last session
int  sessionWipes = 0;            // wipes in the current / last session
unsigned long lastTurnMs = 0;

const char* msg = "";
unsigned long msgUntil = 0;
bool redraw = true;
unsigned long lastDrawMs = 0;

/*
    Measures the resting value at startup (only used to keep numbers near 0)
    Parameters:
        samples (int): Number of readings to average
    Returns:
        avg (float): The startup baseline
*/
float calibrateBaseline(int samples) {
  long sum = 0;
  for (int i = 0; i < samples; i++) sum += ADCTouch.read(TOUCHPIN, 500);
  return (float)sum / samples;
}

/*
    Finds the lowest delta in the recent history (the "no strip touching" level)
    Parameters:
        none
    Returns:
        floorValue (int): Minimum of the last WINDOW deltas
*/
int localFloor() {
  int m = history[0];
  for (int i = 1; i < WINDOW; i++) if (history[i] < m) m = history[i];
  return m;
}

/*
    Tracks strip contacts and decides when one counts as a 90° turn
    Parameters:
        contact (int): Current delta minus the local floor
    Returns:
        result (int): 1 = turn counted, -1 = contact rejected (too long), 0 = nothing
*/
int detectQuarterTurn(int contact) {
  if (!inBump && contact >= BUMP_ON) {
    inBump = true;
    bumpLength = 0;
  }
  if (inBump) {
    bumpLength++;
    if (contact <= BUMP_OFF) {
      inBump = false;
      return (bumpLength <= MAX_BUMP) ? 1 : -1;
    }
  }
  return 0;
}

/*
    Converts a number of 90° turns into sheets of paper
    Parameters:
        quarters (long): Number of 90° turns
    Returns:
        sheets (float): Equivalent number of toilet paper sheets
*/
float quartersToSheets(long quarters) {
  return (quarters / (float)STRIPS) * SHEETS_PER_SPIN;
}

/*
    Writes the saved totals to EEPROM (only called at session end / reset to limit wear)
    Parameters:
        none
    Returns:
        none
*/
void save() {
  EEPROM.put(0, data);
}

/*
    Shows a short framed message on the screen for 1.5 seconds
    Parameters:
        m (const char*): Text to show
    Returns:
        none
*/
void showMsg(const char* m) {
  msg = m;
  msgUntil = millis() + 1500;
  redraw = true;
}

/*
    Updates session, wipe and total counters when a 90° turn is counted
    Parameters:
        now (unsigned long): Current time from millis()
    Returns:
        none
*/
void registerTurn(unsigned long now) {
  if (!sessionActive) {                        // first turn after a long rest: new session
    sessionActive = true;
    sessionQuarters = 0;
    sessionWipes = 0;
    data.sessions++;
  }
  if (sessionWipes == 0 || now - lastTurnMs > WIPE_PAUSE_MS) {
    sessionWipes++;                            // short rest before this turn: new wipe
  }
  sessionQuarters++;
  data.totalQuarters++;
  lastTurnMs = now;
  redraw = true;
}

/*
    Closes the session after a long rest and saves the totals
    Parameters:
        now (unsigned long): Current time from millis()
    Returns:
        none
*/
void checkSessionEnd(unsigned long now) {
  if (sessionActive && now - lastTurnMs > SESSION_GAP_MS) {
    sessionActive = false;
    save();
    Serial.print(F("# Session over: "));
    Serial.print(quartersToSheets(sessionQuarters), 1);
    Serial.print(F(" sheets, "));
    Serial.print(sessionWipes);
    Serial.println(F(" wipes"));
    redraw = true;
  }
}

/*
    Resets all totals and the current session
    Parameters:
        none
    Returns:
        none
*/
void resetAll() {
  data.sessions = 0;
  data.totalQuarters = 0;
  sessionActive = false;
  sessionQuarters = 0;
  sessionWipes = 0;
  save();
  showMsg("ALL RESET");
  Serial.println(F("# All counts reset"));
}

/*
    Prints a one-off summary of the totals to the Serial Monitor
    Parameters:
        none
    Returns:
        none
*/
void printSummary() {
  float total = quartersToSheets(data.totalQuarters);
  Serial.print(F("# Sessions: "));        Serial.print(data.sessions);
  Serial.print(F(" | total sheets: "));   Serial.print(total, 1);
  Serial.print(F(" | avg per session: "));
  Serial.println(data.sessions ? total / data.sessions : 0.0, 1);
}

/*
    Draws the 4-field screen (or a framed message if one is active)
    Parameters:
        none
    Returns:
        none
*/
void drawScreen() {
  char a[10], b[8], c[8], d[10];
  dtostrf(quartersToSheets(sessionQuarters), 1, 1, a);   // AVR sprintf has no %f
  sprintf(b, "%d", sessionWipes);
  sprintf(c, "%u", data.sessions);
  dtostrf(quartersToSheets(data.totalQuarters), 1, 0, d);

  oled.firstPage();
  do {
    if (msgUntil) {
      oled.setFont(u8g2_font_helvB12_tr);
      int w = oled.getStrWidth(msg);
      oled.drawFrame(0, 0, 128, 64);
      oled.drawStr((128 - w) / 2, 38, msg);
    } else {
      oled.setFont(u8g2_font_5x7_tr);
      oled.drawStr(0, 7, sessionActive ? "SESS SHEETS" : "LAST SHEETS");
      oled.drawStr(68, 7, sessionActive ? "SESS WIPES" : "LAST WIPES");
      oled.drawHLine(0, 31, 128);
      oled.drawStr(0, 41, "SESSIONS");
      oled.drawStr(68, 41, "TOTAL SHEETS");

      oled.setFont(u8g2_font_helvB12_tr);
      oled.drawStr(0, 25, a);
      oled.drawStr(68, 25, b);
      oled.drawStr(0, 59, c);
      oled.drawStr(68, 59, d);
    }
  } while (oled.nextPage());
}

/*
    Prints one log line: usage first, then the raw sensor data
    Parameters:
        delta (int): Current reading minus baseline
        contact (int): Delta minus local floor
        result (int): Output of detectQuarterTurn on this reading
    Returns:
        none
*/
void printLog(int delta, int contact, int result) {
  Serial.print(F("touching:"));       Serial.print(inBump ? 1 : 0);
  Serial.print(F(",sheets:"));        Serial.print(quartersToSheets(sessionQuarters), 1);
  Serial.print(F(",wipes:"));         Serial.print(sessionWipes);
  Serial.print(F(",fullTurns:"));     Serial.print(data.totalQuarters / STRIPS);
  Serial.print(F(",plus90:"));        Serial.print(data.totalQuarters % STRIPS);
  Serial.print(F(",turns90Total:"));  Serial.print(data.totalQuarters);
  // --- other data ---
  Serial.print(F(",sessions:"));      Serial.print(data.sessions);
  Serial.print(F(",totalSheets:"));   Serial.print(quartersToSheets(data.totalQuarters), 1);
  Serial.print(F(",inSession:"));     Serial.print(sessionActive ? 1 : 0);
  Serial.print(F(",delta:"));         Serial.print(delta);
  Serial.print(F(",contact:"));       Serial.print(contact);
  Serial.print(F(",rejected:"));      Serial.print(rejected);
  Serial.print(F(",newTurn:"));       Serial.println(result == 1 ? 1 : 0);
}

void setup() {
  Serial.begin(115200);
  // oled.setBusClock(1000000);       // uncomment if the screen shows garbage or stays blank
  oled.begin();

  EEPROM.get(0, data);
  if (data.magic != MAGIC) {
    data.magic = MAGIC;
    data.sessions = 0;
    data.totalQuarters = 0;
    save();
  }

  showMsg("CALIBRATING");                     // don't touch the roll during this
  drawScreen();
  baseline = calibrateBaseline(50);
  for (int i = 0; i < WINDOW; i++) history[i] = 0;

  showMsg("READY");
  printSummary();
}

void loop() {
  unsigned long now = millis();

  // ----- sensor -----
  int delta = ADCTouch.read(TOUCHPIN, RESOLUTION) - (int)baseline;
  history[idx] = delta;
  idx = (idx + 1) % WINDOW;

  int contact = delta - localFloor();
  int result = detectQuarterTurn(contact);
  if (result == 1)  registerTurn(now);
  if (result == -1) rejected++;

  checkSessionEnd(now);
  printLog(delta, contact, result);

  // ----- Serial Monitor commands -----
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 's') printSummary();
    if (c == 'x') resetAll();
  }

  // ----- screen (never while a strip is touching, so no contact is missed) -----
  if (msgUntil && now > msgUntil) {
    msgUntil = 0;
    redraw = true;
  }
  if (redraw && !inBump && now - lastDrawMs > REDRAW_EVERY_MS) {
    drawScreen();
    redraw = false;
    lastDrawMs = now;
  }
}
