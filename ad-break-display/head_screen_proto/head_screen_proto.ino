/*
  Image slideshow - TFT display
  Board:  Arduino Uno + Adafruit 1.8" TFT Shield v2 (ST7735, seesaw backlight, microSD)
  Libs:   Adafruit GFX, Adafruit ST7735 and ST7789, Adafruit seesaw (SD is built in)

  Shows 01.BMP, 02.BMP ... from the microSD card in a loop.
  Images: 24-bit BMP, 128x160 (portrait), in the root folder of the card.
*/

#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_seesaw.h>
#include <Adafruit_TFTShield18.h>

Adafruit_TFTShield18 ss;

#define SD_CS    4
#define TFT_CS  10
#define TFT_DC   8
#define TFT_RST -1
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

// ---- change these ----
const uint8_t NUM_IMAGES = 7;          // how many NN.BMP files are on the card
const unsigned long IMAGE_MS = 5000;   // time each image stays up
#define ROTATION 0                     // 0 = portrait (128x160)

#define BUFFPIXEL 20

uint8_t imageNum = 1;
unsigned long shownAt = 0;

// ------------------------------------------------------------------
void setup() {
  pinMode(SD_CS, OUTPUT);       // keep the SD card off the shared SPI bus for now
  digitalWrite(SD_CS, HIGH);
  pinMode(13, OUTPUT);

  if (!ss.begin()) {            // seesaw not found: blink the Uno LED forever
    while (1) {
      digitalWrite(13, HIGH); delay(150);
      digitalWrite(13, LOW);  delay(150);
    }
  }
  ss.setBacklight(TFTSHIELD_BACKLIGHT_OFF);
  ss.tftReset();
  tft.initR(INITR_BLACKTAB);    // if colours/edges look off, try INITR_GREENTAB
  tft.setRotation(ROTATION);
  ss.setBacklight(TFTSHIELD_BACKLIGHT_ON);
  tft.fillScreen(0x0000);

  if (!SD.begin(SD_CS)) {
    showMessage(F("NO SD CARD"), F(""));
    while (1);
  }

  showImage(imageNum);
  shownAt = millis();
}

void loop() {
  if (millis() - shownAt >= IMAGE_MS) {
    imageNum = (imageNum % NUM_IMAGES) + 1;
    showImage(imageNum);
    shownAt = millis();
  }
}

// ------------------------------------------------------------------
void showImage(uint8_t n) {
  char name[12];
  snprintf(name, sizeof(name), "%02d.BMP", n);
  if (!bmpDraw(name, 0, 0)) {
    showMessage(F("CANT READ"), name);
  }
}

void showMessage(const __FlashStringHelper *a, const char *b) {
  tft.fillScreen(0x0000);
  tft.setTextSize(2);
  tft.setTextColor(0xF800);
  tft.setCursor(4, 50);
  tft.print(a);
  tft.setCursor(4, 74);
  tft.print(b);
}

void showMessage(const __FlashStringHelper *a, const __FlashStringHelper *b) {
  tft.fillScreen(0x0000);
  tft.setTextSize(2);
  tft.setTextColor(0xF800);
  tft.setCursor(4, 50);
  tft.print(a);
  tft.setCursor(4, 74);
  tft.print(b);
}

// ------------------------------------------------------------------
// Draw a 24-bit BMP from the SD card (based on Adafruit's shield example)
bool bmpDraw(const char *filename, int16_t x, int16_t y) {
  File     bmpFile;
  int      bmpWidth, bmpHeight;
  uint8_t  bmpDepth;
  uint32_t bmpImageoffset;
  uint32_t rowSize;
  uint8_t  sdbuffer[3 * BUFFPIXEL];
  uint8_t  buffidx = sizeof(sdbuffer);
  bool     goodBmp = false;
  bool     flip    = true;
  int      w, h, row, col;
  uint8_t  r, g, b;
  uint32_t pos = 0;

  if ((x >= tft.width()) || (y >= tft.height())) return false;

  bmpFile = SD.open(filename);
  if (!bmpFile) return false;

  if (read16(bmpFile) == 0x4D42) {            // BMP signature
    (void)read32(bmpFile);                    // file size
    (void)read32(bmpFile);                    // creator bytes
    bmpImageoffset = read32(bmpFile);         // start of image data
    (void)read32(bmpFile);                    // header size
    bmpWidth  = read32(bmpFile);
    bmpHeight = read32(bmpFile);
    if (read16(bmpFile) == 1) {               // planes
      bmpDepth = read16(bmpFile);
      if ((bmpDepth == 24) && (read32(bmpFile) == 0)) {   // 24-bit, uncompressed
        goodBmp = true;
        rowSize = (bmpWidth * 3 + 3) & ~3;
        if (bmpHeight < 0) { bmpHeight = -bmpHeight; flip = false; }

        w = bmpWidth;
        h = bmpHeight;
        if ((x + w - 1) >= tft.width())  w = tft.width()  - x;
        if ((y + h - 1) >= tft.height()) h = tft.height() - y;

        tft.startWrite();
        tft.setAddrWindow(x, y, w, h);

        for (row = 0; row < h; row++) {
          if (flip) pos = bmpImageoffset + (bmpHeight - 1 - row) * rowSize;
          else      pos = bmpImageoffset + row * rowSize;

          if (bmpFile.position() != pos) {
            tft.endWrite();
            bmpFile.seek(pos);
            buffidx = sizeof(sdbuffer);       // force buffer reload
            tft.startWrite();
          }

          for (col = 0; col < w; col++) {
            if (buffidx >= sizeof(sdbuffer)) {
              tft.endWrite();
              bmpFile.read(sdbuffer, sizeof(sdbuffer));
              buffidx = 0;
              tft.startWrite();
            }
            b = sdbuffer[buffidx++];
            g = sdbuffer[buffidx++];
            r = sdbuffer[buffidx++];
            tft.pushColor(tft.color565(r, g, b));
          }
        }
        tft.endWrite();
      }
    }
  }

  bmpFile.close();
  return goodBmp;
}

uint16_t read16(File &f) {
  uint16_t result;
  ((uint8_t *)&result)[0] = f.read();
  ((uint8_t *)&result)[1] = f.read();
  return result;
}

uint32_t read32(File &f) {
  uint32_t result;
  ((uint8_t *)&result)[0] = f.read();
  ((uint8_t *)&result)[1] = f.read();
  ((uint8_t *)&result)[2] = f.read();
  ((uint8_t *)&result)[3] = f.read();
  return result;
}
