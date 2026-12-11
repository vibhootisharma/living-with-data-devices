// RECEIVER Arduino: RFM69 radio -> LCD1602 (16x2, 4-bit parallel)
// Libraries: RadioHead, LiquidCrystal (built in)
//
// Two kinds of packet:
//   App mode:    AppName|seconds          ->  "Active: <app>" / "Usage: 1m32s"
//   Music mode:  M|Title - Artist|lyric   ->  title on top row, lyric on bottom row
// Text longer than the screen scrolls.

#include <SPI.h>
#include <RH_RF69.h>
#include <LiquidCrystal.h>

// ---- Radio settings (must match sender) ----
#define RF69_FREQ   868.0
#define RFM69_CS    4
#define RFM69_INT   3
#define RFM69_RST   2

uint8_t ENCRYPT_KEY[16] = {'U','A','L','-','a','n','o','n','-','k','e','y','-','0','1','!'};

// ---- LCD pins (4-bit mode). Radio uses 2,3,4,11,12,13 so LCD uses A0-A5 ----
#define LCD_RS  A0
#define LCD_E   A1
#define LCD_D4  A2
#define LCD_D5  A3
#define LCD_D6  A4
#define LCD_D7  A5

// ---- LCD contrast via PWM on pin 9 (wire pin 9 -> LCD pin 3 / V0, no pot needed) ----
#define LCD_CONTRAST_PIN  9
#define LCD_CONTRAST      100   // try 70-150

// ---- Scrolling ----
#define SCROLL_GAP        3     // blank characters between repeats of a looping name
#define HOLD_MS           800   // pause before scrolling starts
#define TITLE_STEP_MS     350   // lower = faster
#define LYRIC_STEP_MS     220
#define APP_STEP_MS       350

const unsigned long SIGNAL_TIMEOUT_MS = 10000;  // show "No signal" after this

struct Scroller {
  char text[40];
  uint8_t len;
  uint8_t pos;
  uint8_t row;
  uint8_t col;
  uint8_t width;
  bool wrap;                 // true: loops forever. false: scrolls to the end and stops.
  unsigned int stepMs;
  unsigned long startedAt;
  unsigned long lastStep;
};

enum Mode { MODE_NONE, MODE_APP, MODE_MUSIC };

// Explicit prototypes (keeps the older Arduino IDE's auto-prototyping out of trouble)
void configScroller(Scroller &s, uint8_t row, uint8_t col, uint8_t width, bool wrap, unsigned int stepMs);
void drawScroller(Scroller &s);
void setScroller(Scroller &s, const char *text);
void tickScroller(Scroller &s);
void enterMode(Mode m);

RH_RF69 rf69(RFM69_CS, RFM69_INT);
LiquidCrystal lcd(LCD_RS, LCD_E, LCD_D4, LCD_D5, LCD_D6, LCD_D7);

Scroller top;
Scroller bottom;
Mode mode = MODE_NONE;
unsigned long lastRx = 0;
bool showingNoSignal = false;

void handlePacket(char *msg);

// Print text padded to 16 chars so old characters get overwritten (no flicker from clear())
void printLine(uint8_t row, const char *text) {
  char out[17];
  snprintf(out, sizeof(out), "%-16s", text);
  lcd.setCursor(0, row);
  lcd.print(out);
}

// 92 -> "92s", 125 -> "2m05s", 3700 -> "1h01m"
void formatDuration(unsigned long s, char *out, size_t n) {
  if (s < 60)        snprintf(out, n, "%lus", s);
  else if (s < 3600) snprintf(out, n, "%lum%02lus", s / 60, s % 60);
  else               snprintf(out, n, "%luh%02lum", s / 3600, (s % 3600) / 60);
}

void configScroller(Scroller &s, uint8_t row, uint8_t col, uint8_t width, bool wrap, unsigned int stepMs) {
  s.text[0] = '\0';
  s.len = 0;
  s.pos = 0;
  s.row = row;
  s.col = col;
  s.width = width;
  s.wrap = wrap;
  s.stepMs = stepMs;
  s.startedAt = millis();
  s.lastStep = millis();
}

void drawScroller(Scroller &s) {
  char win[17];
  uint8_t cycle = s.len + SCROLL_GAP;
  for (uint8_t i = 0; i < s.width; i++) {
    uint8_t idx = s.pos + i;
    if (s.wrap && s.len > s.width) idx %= cycle;
    win[i] = (idx < s.len) ? s.text[idx] : ' ';
  }
  win[s.width] = '\0';
  lcd.setCursor(s.col, s.row);
  lcd.print(win);
}

// New text restarts the scroll; identical text keeps scrolling where it is.
void setScroller(Scroller &s, const char *text) {
  if (strncmp(text, s.text, sizeof(s.text) - 1) != 0) {
    strncpy(s.text, text, sizeof(s.text) - 1);
    s.text[sizeof(s.text) - 1] = '\0';
    s.len = strlen(s.text);
    s.pos = 0;
    s.startedAt = millis();
    s.lastStep = millis();
  }
  drawScroller(s);
}

void tickScroller(Scroller &s) {
  if (s.len <= s.width) return;
  unsigned long now = millis();
  if (now - s.startedAt < HOLD_MS) return;
  if (now - s.lastStep < s.stepMs) return;
  s.lastStep = now;
  if (s.wrap) {
    s.pos = (s.pos + 1) % (s.len + SCROLL_GAP);
    if (s.pos == 0) s.startedAt = now;   // pause again at the start of each loop
  } else if (s.pos < s.len - s.width) {
    s.pos++;
  } else {
    return;
  }
  drawScroller(s);
}

void enterMode(Mode m) {
  if (mode == m) return;
  mode = m;
  lcd.clear();
  if (m == MODE_APP) {
    lcd.setCursor(0, 0);
    lcd.print("Active: ");
    configScroller(top, 0, 8, 8, true, APP_STEP_MS);      // 8 characters after "Active: "
    configScroller(bottom, 1, 0, 16, false, LYRIC_STEP_MS);
  } else if (m == MODE_MUSIC) {
    configScroller(top, 0, 0, 16, true, TITLE_STEP_MS);
    configScroller(bottom, 1, 0, 16, false, LYRIC_STEP_MS);
  }
}

void setup() {
  pinMode(LCD_CONTRAST_PIN, OUTPUT);
  analogWrite(LCD_CONTRAST_PIN, LCD_CONTRAST);

  lcd.begin(16, 2);
  printLine(0, "Starting radio..");

  pinMode(RFM69_RST, OUTPUT);
  digitalWrite(RFM69_RST, LOW);
  delay(10);
  digitalWrite(RFM69_RST, HIGH);
  delay(10);
  digitalWrite(RFM69_RST, LOW);
  delay(10);

  if (!rf69.init() || !rf69.setFrequency(RF69_FREQ)) {
    printLine(0, "Radio failed");
    printLine(1, "Check wiring");
    while (1);
  }
  rf69.setTxPower(20, true);
  rf69.setEncryptionKey(ENCRYPT_KEY);

  printLine(0, "Waiting for");
  printLine(1, "tracker...");
  lastRx = millis();
}

void loop() {
  if (rf69.available()) {
    uint8_t buf[RH_RF69_MAX_MESSAGE_LEN];
    uint8_t len = sizeof(buf);
    if (rf69.recv(buf, &len)) {
      buf[len] = '\0';
      handlePacket((char *)buf);
      lastRx = millis();
      showingNoSignal = false;
    }
  }

  if (!showingNoSignal && millis() - lastRx > SIGNAL_TIMEOUT_MS) {
    printLine(0, "No signal");
    printLine(1, "");
    showingNoSignal = true;
    mode = MODE_NONE;          // so the next packet redraws everything
  }

  if (!showingNoSignal && mode != MODE_NONE) {
    tickScroller(top);
    tickScroller(bottom);
  }
}

void handlePacket(char *msg) {
  // Music packet:  M|title|lyric
  if (msg[0] == 'M' && msg[1] == '|') {
    char *titleEnd = strchr(msg + 2, '|');
    if (titleEnd) {
      *titleEnd = '\0';
      enterMode(MODE_MUSIC);
      setScroller(top, msg + 2);
      setScroller(bottom, titleEnd + 1);
      return;
    }
  }

  // App packet:  AppName|seconds
  char *sep = strchr(msg, '|');
  if (!sep) return;            // ignore malformed packets
  *sep = '\0';
  unsigned long secs = strtoul(sep + 1, NULL, 10);

  enterMode(MODE_APP);
  setScroller(top, msg);

  char line1[17], dur[12];
  formatDuration(secs, dur, sizeof(dur));
  snprintf(line1, sizeof(line1), "Usage: %s", dur);
  setScroller(bottom, line1);
}
