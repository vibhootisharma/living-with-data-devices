// SENDER Arduino: USB serial (from Python tracker) -> RFM69 radio
// Library needed: RadioHead (Library Manager -> "RadioHead" by Mike McCauley)
//
// Serial protocol (115200 baud), one line per update:
//   AppName|seconds\n      e.g.  Figma|92

#include <SPI.h>
#include <RH_RF69.h>

// ---- Radio settings (must match receiver) ----
#define RF69_FREQ   868.0   // 868.0 for UK/EU, 915.0 for US, 433.0 for 433MHz boards.
                            // Check the label on your module!
#define RFM69_CS    4
#define RFM69_INT   3       // G0 pin on the breakout
#define RFM69_RST   2

// Same 16-byte key on both Arduinos
uint8_t ENCRYPT_KEY[16] = {'U','A','L','-','a','n','o','n','-','k','e','y','-','0','1','!'};

RH_RF69 rf69(RFM69_CS, RFM69_INT);

const uint8_t MAX_PAYLOAD = 40;   // RadioHead limit is 60
char lineBuf[MAX_PAYLOAD + 1];
uint8_t lineLen = 0;

void setup() {
  Serial.begin(115200);

  pinMode(RFM69_RST, OUTPUT);
  digitalWrite(RFM69_RST, LOW);
  delay(10);
  digitalWrite(RFM69_RST, HIGH);
  delay(10);
  digitalWrite(RFM69_RST, LOW);
  delay(10);

  if (!rf69.init()) {
    Serial.println(F("ERR: radio init failed (check wiring)"));
    while (1);
  }
  if (!rf69.setFrequency(RF69_FREQ)) {
    Serial.println(F("ERR: setFrequency failed"));
    while (1);
  }
  rf69.setTxPower(20, true);          // true = high-power HCW module
  rf69.setEncryptionKey(ENCRYPT_KEY);

  Serial.println(F("READY"));
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (lineLen > 0) transmit();
      lineLen = 0;
    } else if (lineLen < MAX_PAYLOAD) {
      lineBuf[lineLen++] = c;
    }
    // characters beyond MAX_PAYLOAD are dropped
  }
}

void transmit() {
  rf69.send((uint8_t *)lineBuf, lineLen);
  rf69.waitPacketSent();
  Serial.print(F("SENT: "));
  Serial.write((uint8_t *)lineBuf, lineLen);
  Serial.println();
}
