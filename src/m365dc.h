#pragma once
#ifndef M365DC_H
#define M365DC_H

#include <Arduino.h>

struct M365DashData {
  uint8_t  throttle;
  uint8_t  brake;
  bool     button;
  uint32_t lastUpdateMs;
};

class M365DC {
public:
  M365DC();

  void begin(HardwareSerial &bus = Serial1,
             int rxPin = 9,
             int txPin = 8,
             int btnPin = 10,
             uint32_t baud = 115200);

  void setControlIndices(uint8_t throttleIdx, uint8_t brakeIdx);

  void send2dash(uint8_t battPercent,
                 uint8_t speedKmh,
                 uint8_t driveMode,
                 bool    lightOn,
                 uint8_t errorCode);

  void poll();

  M365DashData getDashData() const;

private:
  HardwareSerial *m_bus;
  int   m_rxPin;
  int   m_txPin;
  int   m_btnPin;
  bool  m_btnActiveLow;
  bool  m_started;

  int8_t m_throttleIdx;
  int8_t m_brakeIdx;

  static const uint8_t MAX_FRAME = 64;

  uint8_t m_len;
  uint8_t m_buf[MAX_FRAME];
  uint8_t m_idx;
  uint8_t m_expected;

  enum RxState : uint8_t {
    WAIT_HEADER1,
    WAIT_HEADER2,
    READ_LEN,
    READ_BODY
  } m_state;

  M365DashData m_last;

  void resetParser();
  void handleByte(uint8_t b);
  void handleFrame(const uint8_t *data, uint8_t len);
};

extern M365DC M365;

inline void send2dash(uint8_t battPercent,
                      uint8_t speedKmh,
                      uint8_t driveMode,
                      bool    lightOn,
                      uint8_t errorCode)
{
  M365.send2dash(battPercent, speedKmh, driveMode, lightOn, errorCode);
}

inline M365DashData GetDashData()
{
  return M365.getDashData();
}

#endif // M365DC_H
