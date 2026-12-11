// RECEIVER Arduino: RFM69 radio -> LCD1602 (16x2, 4-bit parallel)
// Libraries: RadioHead, LiquidCrystal (built in)
//
// Packet format: AppName|seconds     e.g.  Figma|92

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
#define LCD_CONTRAST      100   // same value that worked in your test; try 70-150

RH_RF69 rf69(RFM69_CS, RFM69_INT);
LiquidCrystal lcd(LCD_RS, LCD_E, LCD_D4, LCD_D5, LCD_D6, LCD_D7);

const unsigned long SIGNAL_TIMEOUT_MS = 10000;  // show "No signal" after this
unsigned long lastRx = 0;
bool showingNoSignal = false;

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
  }
}

void handlePacket(char *msg) {
  char *sep = strchr(msg, '|');
  if (!sep) return;           // ignore malformed packets
  *sep = '\0';
  const char *app = msg;
  unsigned long secs = strtoul(sep + 1, NULL, 10);

  char line0[17], line1[17], dur[12];

  // "Active: " is 8 chars, leaving 8 for the app name
  snprintf(line0, sizeof(line0), "Active: %.8s", app);

  formatDuration(secs, dur, sizeof(dur));
  snprintf(line1, sizeof(line1), "Usage: %s", dur);

  printLine(0, line0);
  printLine(1, line1);
}
