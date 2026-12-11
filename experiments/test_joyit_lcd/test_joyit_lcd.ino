#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>

#define TFT_CS  -1   // no CS pin on this module
#define TFT_DC   9
#define TFT_RST  8

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

// Colours
uint16_t CREAM, TAN, GLASS, RED, PINK, BLUE;

// Draws one googly eye: white, pupil, tiny highlight
void eye(int x, int y, int r, int dx, int dy, uint16_t pupilCol) {
  tft.fillCircle(x, y, r, ST77XX_WHITE);
  tft.drawCircle(x, y, r, 0x8410);               // grey rim
  int pr = r * 0.55;
  tft.fillCircle(x + dx, y + dy, pr, pupilCol);
  tft.fillCircle(x + dx - pr / 3, y + dy - pr / 3, max(1, pr / 4), ST77XX_WHITE);
}

void drawFace() {
  tft.fillScreen(CREAM);

  // Clear disc (the "lens")
  tft.drawCircle(64, 64, 62, GLASS);

  // Popsicle-stick neck
  tft.fillRect(50, 108, 28, 20, TAN);

  // Eyes (x, y, radius, pupil offset x/y, pupil colour)
  eye(55, 38, 8,  -2,  2, BLUE);
  eye(73, 42, 9,   0,  3, BLUE);
  eye(90, 34, 7,   2,  1, BLUE);
  eye(42, 53, 9,  -1,  1, ST77XX_BLACK);
  eye(92, 53, 6,   0,  1, ST77XX_BLACK);
  eye(66, 68, 13,  0,  0, ST77XX_BLACK);   // big centre eye
  eye(45, 75, 7,   0,  1, ST77XX_BLACK);
  eye(94, 75, 10,  0,  1, ST77XX_BLACK);

  // Lips
  tft.fillRoundRect(36, 88, 60, 26, 10, RED);
  tft.fillRoundRect(43, 95, 46, 12, 5, PINK);

  // Teeth line (zigzag)
  for (int x = 46; x < 86; x += 4) {
    tft.drawLine(x, 100, x + 2, 104, ST77XX_BLACK);
    tft.drawLine(x + 2, 104, x + 4, 100, ST77XX_BLACK);
  }
}

void setup() {
  // Use INITR_BLACKTAB for 128x160, INITR_144GREENTAB for 128x128
  tft.initR(INITR_144GREENTAB);
  tft.setRotation(0);

  CREAM = tft.color565(245, 235, 215);
  TAN   = tft.color565(225, 190, 150);
  GLASS = tft.color565(190, 200, 205);
  RED   = tft.color565(230, 30, 20);
  PINK  = tft.color565(245, 150, 150);
  BLUE  = tft.color565(70, 120, 190);

  drawFace();
}

void loop() {}
