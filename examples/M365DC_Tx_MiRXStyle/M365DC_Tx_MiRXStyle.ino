#include <Arduino.h>
#include <m365dc.h>

#ifndef RX_PIN
#define RX_PIN 9
#endif

#ifndef TX_PIN
#define TX_PIN 8
#endif

#ifndef DASH_BTN_PIN
#define DASH_BTN_PIN 10
#endif

HardwareSerial& MIBUS = Serial1;

static bool g_lightOn = false;
static uint8_t g_driveMode = 0;
static const uint32_t DOUBLE_CLICK_MS = 350;

void setup() {
  Serial.begin(115200);
  delay(500);

  M365.begin(MIBUS, RX_PIN, TX_PIN, DASH_BTN_PIN, 115200);
  M365.setControlIndices(4, 5);

  Serial.println(F("M365DC_Tx_MiRXStyle start"));
}

static void cycleDriveMode() {
  g_driveMode = (g_driveMode + 1) & 0x03;
  Serial.print(F("DriveMode -> "));
  Serial.println(g_driveMode);
}

void loop() {
  M365.poll();

  uint32_t now = millis();

  static uint32_t lastTx = 0;
  if (now - lastTx > 60) {
    lastTx = now;

    static uint8_t demoSpeed = 0;
    demoSpeed = (demoSpeed + 1) % 30;

    uint8_t battPct   = 50;
    uint8_t driveMode = g_driveMode;
    bool    lightOn   = g_lightOn;
    uint8_t errorCode = 0;

    send2dash(battPct, demoSpeed, driveMode, lightOn, errorCode);
  }

  M365DashData d = GetDashData();

  static bool lastBtn = false;
  static uint8_t clickCount = 0;
  static uint32_t lastClickTime = 0;

  bool btn = d.button;

  if (btn && !lastBtn) {
    uint32_t nowClick = now;

    if (clickCount == 0 || (nowClick - lastClickTime) > DOUBLE_CLICK_MS) {
      clickCount = 1;
      lastClickTime = nowClick;
    } else {
      clickCount++;
      lastClickTime = nowClick;
    }
  }
  lastBtn = btn;

  if (clickCount > 0 && (now - lastClickTime) > DOUBLE_CLICK_MS) {
    if (clickCount == 1) {
      g_lightOn = !g_lightOn;
      Serial.print(F("Light toggle -> "));
      Serial.println(g_lightOn ? F("ON") : F("OFF"));
    } else if (clickCount >= 2) {
      cycleDriveMode();
    }
    clickCount = 0;
  }

  static uint32_t lastPrint = 0;
  if (now - lastPrint > 0) {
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
