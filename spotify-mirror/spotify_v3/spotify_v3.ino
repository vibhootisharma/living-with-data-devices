// Website mirror for the Adafruit 1.8" TFT Shield (seesaw version) on an Arduino Uno.
// The laptop sends small blocks of picture over USB; this sketch draws each
// block at double size so an 80x64 picture fills the 160x128 screen.
// Version 4: also draws full-size blocks (song and account screens) and tells the
// laptop when the joystick is pressed, so it can skip to the next screen.

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Adafruit_seesaw.h>
#include <Adafruit_TFTShield18.h>

#define TFT_CS   10
#define TFT_DC    8
#define TFT_RST  -1          // the shield resets the screen itself
#define BAUD     1000000     // must match BAUD in tft_mirror.py
#define BUF_SIZE 640         // biggest block the laptop may send, in bytes
#define VERSION  '4'         // the laptop script checks this before starting

Adafruit_TFTShield18 ss;
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

uint8_t buf[BUF_SIZE];
uint8_t srcW, srcH;          // picture size in big pixels (half the screen each way)
uint8_t HI[64], LO[32];      // tables that turn one colour byte into the screen's 16-bit colour
bool joystickWasDown = false;
bool pressWaiting = false;   // pressed since the laptop last heard about it
unsigned long lastJoystickCheck = 0;

// Builds the colour tables once at startup.
void buildColourTables() {
  for (uint8_t i = 0; i < 64; i++) {            // top six bits: RRRGGG
    uint8_t r = i >> 3, g = i & 7;
    uint8_t r5 = (r << 2) | (r >> 1);
    HI[i] = (r5 << 3) | g;
  }
  for (uint8_t i = 0; i < 32; i++) {            // bottom five bits: GGGBB
    uint8_t g = i >> 2, b = i & 3;
    uint8_t b5 = (b << 3) | (b << 1) | (b >> 1);
    LO[i] = (g << 5) | b5;
  }
}

// Reads exactly n bytes from the laptop. Gives up if the line goes quiet.
bool readExact(uint8_t *dst, uint16_t n) {
  uint32_t idle = 0;
  while (n) {
    if (Serial.available()) {
      *dst++ = Serial.read();
      n--;
      idle = 0;
    } else if (++idle > 100000UL) {
      return false;
    }
  }
  return true;
}

// Something arrived garbled: wait for the line to go quiet, then ask for a fresh picture.
void askForResend() {
  unsigned long quietSince = millis();
  while (millis() - quietSince < 150) {
    if (Serial.available()) {
      Serial.read();
      quietSince = millis();
    }
  }
  Serial.write('E');
}

// Draws the block in buf at double size. fullColour = two bytes per pixel.
// step = 1 draws rows y, y+1, y+2...   step = 2 draws every other row (y, y+2, y+4...).
void drawBlock(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t step, bool fullColour) {
  uint8_t *row = buf;
  uint8_t rowBytes = fullColour ? w * 2 : w;
  tft.startWrite();
  for (uint8_t j = 0; j < h; j++) {
    tft.setAddrWindow(x * 2, (y + j * step) * 2, w * 2, 2);
    for (uint8_t pass = 0; pass < 2; pass++) {  // each row is drawn twice
      uint8_t *p = row;
      for (uint8_t i = 0; i < w; i++) {
        uint8_t hi, lo;
        if (fullColour) {
          hi = *p++;
          lo = *p++;
        } else {
          uint8_t c = *p++;
          hi = HI[c >> 2];
          lo = LO[c & 0x1F];
        }
        SPI.transfer(hi); SPI.transfer(lo);     // each pixel is drawn twice
        SPI.transfer(hi); SPI.transfer(lo);
      }
    }
    row += rowBytes;
  }
  tft.endWrite();
}

// Looks at the joystick (at most every 20 ms) and remembers a fresh press.
void checkJoystick() {
  if (millis() - lastJoystickCheck < 20) return;
  lastJoystickCheck = millis();
  bool down = !(ss.readButtons() & TFTSHIELD_BUTTON_IN);   // pressed reads as low
  if (down && !joystickWasDown) pressWaiting = true;
  joystickWasDown = down;
}

// Tells the laptop "done": K, or k if the joystick was pressed since the last reply.
// The laptop waits for this reply before sending more, so reading the joystick
// here never makes the Uno miss incoming picture data.
void reply() {
  checkJoystick();
  Serial.write(pressWaiting ? 'k' : 'K');
  pressWaiting = false;
}

void turnScreen(uint8_t r) {
  tft.setRotation(r & 3);
  tft.fillScreen(ST77XX_BLACK);
  srcW = tft.width() / 2;
  srcH = tft.height() / 2;
}

void setup() {
  Serial.begin(BAUD);
  buildColourTables();

  if (!ss.begin()) {
    while (1);                                  // shield not found
  }
  ss.setBacklight(TFTSHIELD_BACKLIGHT_OFF);
  ss.tftReset();
  tft.initR(INITR_BLACKTAB);
  turnScreen(1);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(14, 60);
  tft.print(F("Waiting for laptop..."));
  ss.setBacklight(TFTSHIELD_BACKLIGHT_ON);

  Serial.write('K');                            // tell the laptop we're ready
}

void loop() {
  if (!Serial.available()) return;
  uint8_t cmd = Serial.read();

  if (cmd == 'V') {                             // V: the laptop asks which version this is
    Serial.write(VERSION);

  } else if (cmd == 'B') {                      // B: the laptop asks about the joystick
    reply();

  } else if (cmd == 'O') {                      // O + rotation: turn the picture
    uint8_t r;
    if (!readExact(&r, 1)) { askForResend(); return; }
    turnScreen(r);
    reply();

  } else if (cmd == 'P' || cmd == 'Q') {        // P = 1 byte per pixel, Q = 2 bytes per pixel
    bool fullColour = (cmd == 'Q');
    uint8_t hd[5];                              // x, y, width, rows, row step (in big pixels)
    if (!readExact(hd, 5)) { askForResend(); return; }
    uint8_t x = hd[0], y = hd[1], w = hd[2], h = hd[3], step = hd[4];
    if (w == 0 || h == 0 || step == 0 || step > 2) { askForResend(); return; }
    if (x + w > srcW || y + (h - 1) * step >= srcH) { askForResend(); return; }
    uint16_t n = (uint16_t)w * h * (fullColour ? 2 : 1);
    if (n > BUF_SIZE) { askForResend(); return; }
    if (!readExact(buf, n)) { askForResend(); return; }
    drawBlock(x, y, w, h, step, fullColour);
    reply();                                    // done, send the next block

  } else if (cmd == 'R') {                      // R = full-size, full-colour block (text screens)
    uint8_t hd[4];                              // x, y, width, rows in screen pixels
    if (!readExact(hd, 4)) { askForResend(); return; }
    uint8_t x = hd[0], y = hd[1], w = hd[2], h = hd[3];
    if (w == 0 || h == 0 || x + w > tft.width() || y + h > tft.height()) { askForResend(); return; }
    uint16_t n = (uint16_t)w * h * 2;
    if (n > BUF_SIZE) { askForResend(); return; }
    if (!readExact(buf, n)) { askForResend(); return; }
    tft.startWrite();
    tft.setAddrWindow(x, y, w, h);
    for (uint16_t i = 0; i < n; i++) SPI.transfer(buf[i]);
    tft.endWrite();
    reply();                                    // done, send the next block

  } else {
    askForResend();
  }
}
