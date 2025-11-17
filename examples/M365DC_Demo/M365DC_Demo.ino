#include <Arduino.h>
#include <m365dc.h>

void setup() {
  Serial.begin(115200);
  delay(500);

  M365.begin(Serial1, 9, 8, 10, 115200);
  M365.setControlIndices(4, 5);

  Serial.println(F("M365DC Demo start"));
}

void loop() {
  M365.poll();

  static uint32_t lastTx = 0;
  uint32_t now = millis();

  if (now - lastTx > 60) {
    lastTx = now;

    static uint8_t demoSpeed = 0;
    demoSpeed = (demoSpeed + 1) % 30;

    uint8_t battPct   = 80;
    uint8_t driveMode = 1;
    bool    lightOn   = false;
    uint8_t errorCode = 0;

    send2dash(battPct, demoSpeed, driveMode, lightOn, errorCode);
  }

  M365DashData d = GetDashData();

  static uint32_t lastPrint = 0;
  if (now - lastPrint > 500) {
    lastPrint = now;
    Serial.print(F("RX: THR="));
    Serial.print(d.throttle);
    Serial.print(F("  BRK="));
    Serial.print(d.brake);
    Serial.print(F("  BTN="));
    Serial.print(d.button ? F("PRESSED") : F("released"));
    Serial.print(F("  age="));
    Serial.print(now - d.lastUpdateMs);
    Serial.println(F(" ms"));
  }
}
