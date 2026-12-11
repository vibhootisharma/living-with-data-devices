// TOILET TRACKER - copper strip spin counter + OLED + HC-SR04
// Paper counting: original strip detection (the version that counts correctly)
// Screen + session timer: HC-SR04 version
// Uno + Joy-IT 1.3" OLED (SH1106, hardware SPI)
// + 4 copper strips inside the roll, copper band on the holder -> A0
// + HC-SR04 ultrasonic sensor (session timer: a lasting distance change = someone there)
// Libraries: U8g2, ADCTouch
//
// WIRING
// OLED VCC -> 3.3V, GND -> GND
// OLED: SCL/CLK->D13, SDA/MOSI->D11, RST->D4, DC->D5, CS->D6
// Holder copper band -> A0
// HC-SR04: VCC -> 5V, GND -> GND, Trig -> D7, Echo -> D8
//
// STARTUP: keep the roll still AND stand out of the sensor's view (calibrates both)
// SERIAL MONITOR (115200): s = print summary, x = reset all totals
//
// SCREEN (whole numbers; exact values are kept internally and in the log)
//   SHEETS | WIPES | TIME          (current session, or the last one)   • = someone present
//   ---------------+--------------
//   SESSIONS       | TOTAL SHEETS   (since the last reset, survives unplugging)

#include <U8g2lib.h>
#include <ADCTouch.h>
#include <EEPROM.h>

// hardware SPI: clock is always D13, data is always D11
U8G2_SH1106_128X64_NONAME_1_4W_HW_SPI oled(U8G2_R0,
  /* cs=*/ 6, /* dc=*/ 5, /* reset=*/ 4);

#define TOUCHPIN A0
#define RESOLUTION 100
#define WINDOW 80                 // readings to remember for the local floor

// ---------- strip detection (original - counts correctly) ----------
const int BUMP_ON   = 5;          // counts above floor = strip touching
const int BUMP_OFF  = 2;          // back below this = strip has left
const int MAX_BUMP  = 60;         // longer contacts are hands, not strips (in readings)
const int STRIPS    = 4;          // copper strips in the roll (90° apart)

// ---------- HC-SR04 ----------
const byte TRIG_PIN = 7;
const byte ECHO_PIN = 8;
const float CHANGE_CM      = 15.0;             // this much closer than the empty room = a change
const float PRESENT_MAX_CM = 150.0;            // never count anything further than this
const unsigned long ARRIVE_HOLD_MS  = 5000;    // change must last this long to start the timer
const unsigned long GRACE_MS        = 1500;    // short gaps allowed while the change builds up
const unsigned long LEAVE_HOLD_MS   = 5000;    // room looks empty this long = person has left
const unsigned long DIST_EVERY_MS   = 200;     // how often to measure
const unsigned long ECHO_TIMEOUT_US = 25000;   // give up after 25 ms (~4 m)

// ---------- paper and usage ----------
const float SHEETS_PER_SPIN = 8.0 / 3.0;        // measured: 3 spins = 8 sheets
const unsigned long WIPE_PAUSE_MS   = 3000;     // rest longer than this = next wipe
const unsigned long SESSION_GAP_MS  = 120000;   // nobody + no turns this long = session over
const unsigned long REDRAW_EVERY_MS = 300;      // limit screen updates

// ---------- saved data (survives unplugging) ----------
struct Saved {
  byte magic;
  unsigned int sessions;          // sessions since last reset
  long totalQuarters;             // 90° turns since last reset
  unsigned long totalPresentSec;  // seconds someone was present, all sessions
};
Saved data;
const byte MAGIC = 45;            // change and re-upload to wipe everything

// ---------- runtime state: strips ----------
int history[WINDOW];
int idx = 0;
float baseline = 0;
bool inBump = false;
int bumpLength = 0;
long rejected = 0;

// ---------- runtime state: session ----------
bool sessionActive = false;
long sessionQuarters = 0;         // 90° turns in the current / last session
int  sessionWipes = 0;            // wipes in the current / last session
unsigned long sessionPresentMs = 0;  // time someone was present in this session
unsigned long lastTurnMs = 0;
unsigned long lastActivityMs = 0; // last turn or last moment someone was present

// ---------- runtime state: presence ----------
float changeLimitCm = PRESENT_MAX_CM;  // closer than this = a change (set at startup)
float distanceCm = -1;            // last measured distance (-1 = nothing in range)
unsigned long changeSinceMs = 0;  // when the current change began (0 = no change)
unsigned long lastChangeMs = 0;   // last reading that showed a change
bool present = false;             // a lasting change = someone is there
unsigned long lastDistMs = 0;
unsigned long lastLoopMs = 0;
unsigned long lastShownSec = 0;   // to redraw the timer once per second

// ---------- runtime state: screen ----------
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
    Measures the distance to the nearest object in front of the HC-SR04
    Parameters:
        none
    Returns:
        cm (float): Distance in centimetres, or -1 if nothing was detected
*/
float readDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);          // 10 µs pulse starts a measurement
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long us = pulseIn(ECHO_PIN, HIGH, ECHO_TIMEOUT_US);
  if (us == 0) return -1;
  return us / 58.0;                      // ~58 µs per cm, there and back
}

/*
    Measures the empty room and sets how close something must be to count as a change
    Parameters:
        samples (int): Number of distance readings to take
    Returns:
        limit (float): Distance in cm below which a reading counts as a change
*/
float calibrateEmptyRoom(int samples) {
  float nearest = 9999;
  for (int i = 0; i < samples; i++) {
    float d = readDistanceCm();
    if (d > 0 && d < nearest) nearest = d;   // nearest fixed object (wall, door, table)
    delay(60);                               // let echoes die down between pings
  }
  float limit = nearest - CHANGE_CM;
  if (limit > PRESENT_MAX_CM) limit = PRESENT_MAX_CM;
  if (limit < 5) limit = 5;
  return limit;
}

/*
    Starts a new session and clears the per-session counters
    Parameters:
        now (unsigned long): Current time from millis()
    Returns:
        none
*/
void startSession(unsigned long now) {
  sessionActive = true;
  sessionQuarters = 0;
  sessionWipes = 0;
  sessionPresentMs = 0;
  lastActivityMs = now;
  data.sessions++;
  Serial.println(F("# Session started"));
  redraw = true;
}

/*
    Measures distance and decides whether a lasting change (= someone there) is happening
    Parameters:
        now (unsigned long): Current time from millis()
    Returns:
        none
*/
void updatePresence(unsigned long now) {
  // --- take a reading (never while a strip is touching, so no contact is missed) ---
  if (!inBump && now - lastDistMs >= DIST_EVERY_MS) {
    lastDistMs = now;
    distanceCm = readDistanceCm();

    if (distanceCm > 0) {                            // -1 timeouts are ignored completely
      if (distanceCm < changeLimitCm) {              // closer than the empty room
        if (changeSinceMs == 0) changeSinceMs = now;
        lastChangeMs = now;
      } else if (!present && changeSinceMs && now - lastChangeMs > GRACE_MS) {
        changeSinceMs = 0;                           // change didn't last: start over
      }
    }
  }

  // --- change has lasted long enough: someone arrived ---
  if (!present && changeSinceMs && now - changeSinceMs >= ARRIVE_HOLD_MS) {
    present = true;
    if (!sessionActive) startSession(now);
    sessionPresentMs += now - changeSinceMs;         // count from when the change began
    Serial.println(F("# Someone arrived"));
    redraw = true;
  }

  // --- room has looked empty long enough: person left ---
  if (present && now - lastChangeMs > LEAVE_HOLD_MS) {
    present = false;
    changeSinceMs = 0;
    unsigned long waited = now - lastChangeMs;       // remove the waiting time again
    sessionPresentMs = (sessionPresentMs > waited) ? sessionPresentMs - waited : 0;
    Serial.print(F("# Someone left, session time "));
    Serial.print(sessionPresentMs / 1000);
    Serial.println(F(" s"));
    redraw = true;
  }

  if (present) lastActivityMs = now;
}

/*
    Adds the time since the last loop to the session timer while someone is present
    Parameters:
        now (unsigned long): Current time from millis()
    Returns:
        none
*/
void tickTimer(unsigned long now) {
  unsigned long step = now - lastLoopMs;
  lastLoopMs = now;
  if (sessionActive && present) {
    sessionPresentMs += step;
    unsigned long sec = sessionPresentMs / 1000;
    if (sec != lastShownSec) {               // redraw once per second
      lastShownSec = sec;
      redraw = true;
    }
  }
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
    Formats a number of seconds as mm:ss (or h:mm:ss above one hour)
    Parameters:
        sec (unsigned long): Number of seconds
        out (char*): Buffer of at least 10 characters to write into
    Returns:
        none
*/
void formatTime(unsigned long sec, char* out) {
  unsigned int h = sec / 3600;
  unsigned int m = (sec / 60) % 60;
  unsigned int s = sec % 60;
  if (h > 0) sprintf(out, "%u:%02u:%02u", h, m, s);
  else       sprintf(out, "%02u:%02u", m, s);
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
  if (!sessionActive) startSession(now);       // turning without anyone detected also starts one
  if (sessionWipes == 0 || now - lastTurnMs > WIPE_PAUSE_MS) {
    sessionWipes++;                            // short rest before this turn: new wipe
  }
  sessionQuarters++;
  data.totalQuarters++;
  lastTurnMs = now;
  lastActivityMs = now;
  redraw = true;
}

/*
    Closes the session when nobody is present and nothing turned for SESSION_GAP_MS
    Parameters:
        now (unsigned long): Current time from millis()
    Returns:
        none
*/
void checkSessionEnd(unsigned long now) {
  if (sessionActive && !present && now - lastActivityMs > SESSION_GAP_MS) {
    sessionActive = false;
    data.totalPresentSec += sessionPresentMs / 1000;
    save();

    char t[10];
    formatTime(sessionPresentMs / 1000, t);
    Serial.print(F("# Session over: "));
    Serial.print(quartersToSheets(sessionQuarters), 1);
    Serial.print(F(" sheets, "));
    Serial.print(sessionWipes);
    Serial.print(F(" wipes, "));
    Serial.println(t);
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
  data.totalPresentSec = 0;
  sessionActive = false;
  sessionQuarters = 0;
  sessionWipes = 0;
  sessionPresentMs = 0;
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
  char t[10], avg[10];
  formatTime(data.totalPresentSec, t);
  formatTime(data.sessions ? data.totalPresentSec / data.sessions : 0, avg);

  Serial.print(F("# Sessions: "));        Serial.print(data.sessions);
  Serial.print(F(" | total sheets: "));   Serial.print(total, 1);
  Serial.print(F(" | avg sheets: "));
  Serial.print(data.sessions ? total / data.sessions : 0.0, 1);
  Serial.print(F(" | total time: "));     Serial.print(t);
  Serial.print(F(" | avg time: "));       Serial.print(avg);
  Serial.print(F(" | change below: "));   Serial.print(changeLimitCm, 0);
  Serial.println(F(" cm"));
}

/*
    Draws the screen: sheets, wipes and timer on top, totals below
    (sheets are shown rounded to whole numbers; exact values are kept internally)
    Parameters:
        none
    Returns:
        none
*/
void drawScreen() {
  char a[10], b[8], t[10], c[8], d[10];
  dtostrf(quartersToSheets(sessionQuarters), 1, 0, a);     // rounded, no decimals
  sprintf(b, "%d", sessionWipes);
  formatTime(sessionPresentMs / 1000, t);
  sprintf(c, "%u", data.sessions);
  dtostrf(quartersToSheets(data.totalQuarters), 1, 0, d);  // rounded, no decimals

  oled.firstPage();
  do {
    if (msgUntil) {
      oled.setFont(u8g2_font_helvB12_tr);
      int w = oled.getStrWidth(msg);
      oled.drawFrame(0, 0, 128, 64);
      oled.drawStr((128 - w) / 2, 38, msg);
    } else {
      oled.setFont(u8g2_font_5x7_tr);
      oled.drawStr(0, 7, "SHEETS");
      oled.drawStr(46, 7, "WIPES");
      oled.drawStr(78, 7, sessionActive ? "TIME" : "LAST");
      if (present) oled.drawDisc(124, 3, 2);   // dot = someone there
      oled.drawHLine(0, 31, 128);
      oled.drawStr(0, 41, "SESSIONS");
      oled.drawStr(68, 41, "TOTAL SHEETS");

      oled.setFont(u8g2_font_helvB12_tr);
      oled.drawStr(0, 25, a);
      oled.drawStr(46, 25, b);
      oled.drawStr(78, 25, t);
      oled.drawStr(0, 59, c);
      oled.drawStr(68, 59, d);
    }
  } while (oled.nextPage());
}

/*
    Prints one log line every reading (as in the original, so the timing stays the same)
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
  // --- presence ---
  Serial.print(F(",present:"));       Serial.print(present ? 1 : 0);
  Serial.print(F(",distanceCm:"));    Serial.print(distanceCm, 0);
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
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  // oled.setBusClock(1000000);       // uncomment if the screen shows garbage or stays blank
  oled.begin();

  EEPROM.get(0, data);
  if (data.magic != MAGIC) {
    data.magic = MAGIC;
    data.sessions = 0;
    data.totalQuarters = 0;
    data.totalPresentSec = 0;
    save();
  }

  showMsg("CALIBRATING");                     // don't touch the roll, stay out of view
  drawScreen();
  baseline = calibrateBaseline(50);
  changeLimitCm = calibrateEmptyRoom(20);
  for (int i = 0; i < WINDOW; i++) history[i] = 0;

  showMsg("READY");
  printSummary();
  lastLoopMs = millis();
}

void loop() {
  unsigned long now = millis();

  // ----- copper strip sensor (original detection) -----
  int delta = ADCTouch.read(TOUCHPIN, RESOLUTION) - (int)baseline;
  history[idx] = delta;
  idx = (idx + 1) % WINDOW;

  int contact = delta - localFloor();
  int result = detectQuarterTurn(contact);
  if (result == 1)  registerTurn(now);
  if (result == -1) rejected++;

  // ----- HC-SR04 + session timer -----
  updatePresence(now);
  tickTimer(now);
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
