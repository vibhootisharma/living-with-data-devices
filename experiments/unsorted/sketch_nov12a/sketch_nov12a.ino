// Website mirror for the Adafruit 1.8" TFT Shield (seesaw version) on an Arduino Uno.
// The laptop sends small blocks of picture over USB; this sketch draws each
// block at double size so an 80x64 picture fills the 160x128 screen.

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

Adafruit_TFTShield18 ss;
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

uint8_t buf[BUF_SIZE];
uint8_t srcW, srcH;          // picture size in big pixels (half the screen each way)
uint8_t HI[64], LO[32];      // tables that turn one colour byte into the screen's 16-bit colour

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
    } else if (++idle > 300000UL) {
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
void drawBlock(uint8_t x, uint8_t y, uint8_t w, uint8_t h, bool fullColour) {
  uint8_t *row = buf;
  uint8_t rowBytes = fullColour ? w * 2 : w;
  tft.startWrite();
  tft.setAddrWindow(x * 2, y * 2, w * 2, h * 2);
  for (uint8_t j = 0; j < h; j++) {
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

  if (cmd == 'O') {                             // O + rotation: turn the picture
    uint8_t r;
    if (!readExact(&r, 1)) { askForResend(); return; }
    turnScreen(r);
    Serial.write('K');

  } else if (cmd == 'P' || cmd == 'Q') {        // P = 1 byte per pixel, Q = 2 bytes per pixel
    bool fullColour = (cmd == 'Q');
    uint8_t hd[4];                              // x, y, width, height in big pixels
    if (!readExact(hd, 4)) { askForResend(); return; }
    uint8_t x = hd[0], y = hd[1], w = hd[2], h = hd[3];
    if (w == 0 || h == 0 || x + w > srcW || y + h > srcH) { askForResend(); return; }
    uint16_t n = (uint16_t)w * h * (fullColour ? 2 : 1);
    if (n > BUF_SIZE) { askForResend(); return; }
    if (!readExact(buf, n)) { askForResend(); return; }
    drawBlock(x, y, w, h, fullColour);
    Serial.write('K');                          // done, send the next block

  } else {
    askForResend();
  }
}
