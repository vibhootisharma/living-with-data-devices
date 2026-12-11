#include <LiquidCrystal.h>

LiquidCrystal lcd(12, 11, 5, 4, 3, 2);
const int CONTRAST_PIN = 9;
const int CONTRAST_VAL = 120;

// custom bar characters: 1 to 4 pixel columns filled (5 = solid block 255)
byte bar1[8] = {16,16,16,16,16,16,16,16};
byte bar2[8] = {24,24,24,24,24,24,24,24};
byte bar3[8] = {28,28,28,28,28,28,28,28};
byte bar4[8] = {30,30,30,30,30,30,30,30};

int actM = 0, awayM = 0, swCnt = 0, nApps = 0;
char appName[3][9];
int appM[3];

int page = 0;
unsigned long lastFlip = 0;
const unsigned long PAGE_MS = 4000;
bool hasData = false;

char buf[64];
int bufLen = 0;

void fmtTime(int m, char *out) {
  if (m < 60) sprintf(out, "%dm", m);
  else sprintf(out, "%dh%02d", m / 60, m % 60);
}

void drawBar(int col, int row, int cells, int value, int maxv) {
  if (maxv < 1) maxv = 1;
  int units = (long)value * cells * 5 / maxv;
  lcd.setCursor(col, row);
  for (int i = 0; i < cells; i++) {
    int u = units - i * 5;
    if (u >= 5) lcd.write((uint8_t)255);
    else if (u > 0) lcd.write((uint8_t)(u - 1));
    else lcd.print(' ');
  }
}

void showSummary() {
  char a[8], b[8], s[8], line[20];
  fmtTime(actM, a); fmtTime(awayM, b); sprintf(s, "%d", swCnt);
  lcd.setCursor(0, 0); lcd.print("ACT  AWAY SWITCH");
  sprintf(line, "%-5s%-5s%-6s", a, b, s);
  lcd.setCursor(0, 1); lcd.print(line);
}

void showApps() {
  char t[8], line[20];
  for (int r = 0; r < 2; r++) {
    lcd.setCursor(0, r);
    if (r < nApps) {
      sprintf(line, "%-8s", appName[r]);
      lcd.print(line);
      drawBar(8, r, 4, appM[r], appM[0]);
      fmtTime(appM[r], t);
      sprintf(line, "%4s", t);
      lcd.print(line);
    } else {
      lcd.print("                ");
    }
  }
}

void showFocus() {
  int total = actM + awayM;
  int pct = total > 0 ? (long)actM * 100 / total : 0;
  char line[20];
  sprintf(line, "ACTIVE %d%%        ", pct);
  lcd.setCursor(0, 0); lcd.print(line);
  drawBar(0, 1, 16, actM, total);
}

void render() {
  lcd.clear();
  if (page == 0) showSummary();
  else if (page == 1) showApps();
  else showFocus();
}

void parsePacket(char *p) {
  // S,act,away,switches,name,min,name,min,...
  char *tok = strtok(p, ",");
  if (!tok || tok[0] != 'S') return;
  actM  = atoi(strtok(NULL, ","));
  awayM = atoi(strtok(NULL, ","));
  swCnt = atoi(strtok(NULL, ","));
  nApps = 0;
  while (nApps < 3) {
    char *n = strtok(NULL, ",");
    char *m = strtok(NULL, ",");
    if (!n || !m) break;
    strncpy(appName[nApps], n, 8);
    appName[nApps][8] = 0;
    appM[nApps] = atoi(m);
    nApps++;
  }
  hasData = true;
  render();
}

void setup() {
  Serial.begin(9600);
  pinMode(CONTRAST_PIN, OUTPUT);
  analogWrite(CONTRAST_PIN, CONTRAST_VAL);
  lcd.begin(16, 2);
  lcd.createChar(0, bar1);
  lcd.createChar(1, bar2);
  lcd.createChar(2, bar3);
  lcd.createChar(3, bar4);
  lcd.print("Waiting for data");
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { buf[bufLen] = 0; parsePacket(buf); bufLen = 0; }
    else if (c != '\r' && bufLen < 63) buf[bufLen++] = c;
  }
  if (hasData && millis() - lastFlip > PAGE_MS) {
    lastFlip = millis();
    page = (page + 1) % 3;
    render();
  }
}
