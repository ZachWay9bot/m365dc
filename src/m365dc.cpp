#include "m365dc.h"

#ifndef M365DC_BTN_ACTIVE_LOW
  #define M365DC_BTN_ACTIVE_LOW 1
#endif

M365DC M365;

static uint16_t m365_crc16(uint8_t len, const uint8_t *data, uint8_t count)
{
  uint32_t sum = len;
  for (uint8_t i = 0; i < count; ++i) {
    sum += data[i];
  }
  uint16_t crc = (uint16_t)sum ^ 0xFFFF;
  return crc;
}

M365DC::M365DC()
: m_bus(nullptr),
  m_rxPin(9),
  m_txPin(8),
  m_btnPin(10),
  m_btnActiveLow(M365DC_BTN_ACTIVE_LOW),
  m_started(false),
  m_throttleIdx(4),
  m_brakeIdx(5),
  m_len(0),
  m_idx(0),
  m_expected(0),
  m_state(WAIT_HEADER1)
{
  m_last.throttle     = 0;
  m_last.brake        = 0;
  m_last.button       = false;
  m_last.lastUpdateMs = 0;
}

void M365DC::begin(HardwareSerial &bus,
                   int rxPin,
                   int txPin,
                   int btnPin,
                   uint32_t baud)
{
  m_bus = &bus;
  m_rxPin = rxPin;
  m_txPin = txPin;
  m_btnPin = btnPin;
  m_btnActiveLow = M365DC_BTN_ACTIVE_LOW;

  if (m_btnPin >= 0) {
    pinMode(m_btnPin, m_btnActiveLow ? INPUT_PULLUP : INPUT);
  }

  m_bus->begin(baud, SERIAL_8N1, m_rxPin, m_txPin);
  m_started = true;
  resetParser();
}

void M365DC::setControlIndices(uint8_t throttleIdx, uint8_t brakeIdx)
{
  m_throttleIdx = (int8_t)throttleIdx;
  m_brakeIdx    = (int8_t)brakeIdx;
}

void M365DC::resetParser()
{
  m_state    = WAIT_HEADER1;
  m_len      = 0;
  m_idx      = 0;
  m_expected = 0;
}

void M365DC::poll()
{
  if (!m_started || !m_bus) return;

  while (m_bus->available() > 0) {
    uint8_t b = static_cast<uint8_t>(m_bus->read());
    handleByte(b);
  }

  if (m_btnPin >= 0) {
    bool raw = digitalRead(m_btnPin);
    m_last.button = m_btnActiveLow ? (raw == LOW) : (raw == HIGH);
  }
}

M365DashData M365DC::getDashData() const
{
  return m_last;
}

void M365DC::handleByte(uint8_t b)
{
  switch (m_state) {
    case WAIT_HEADER1:
      if (b == 0x55) {
        m_state = WAIT_HEADER2;
      }
      break;

    case WAIT_HEADER2:
      if (b == 0xAA) {
        m_state = READ_LEN;
      } else if (b == 0x55) {
        m_state = WAIT_HEADER2;
      } else {
        m_state = WAIT_HEADER1;
      }
      break;

    case READ_LEN:
      m_len = b;
      if (m_len == 0 || m_len > (uint8_t)(MAX_FRAME - 3)) {
        resetParser();
      } else {
        m_idx      = 0;
        m_expected = (uint8_t)(m_len + 3);
        m_state    = READ_BODY;
      }
      break;

    case READ_BODY:
      if (m_idx < MAX_FRAME) {
        m_buf[m_idx++] = b;
      }
      if (m_idx >= m_expected) {
        handleFrame(m_buf, m_idx);
        resetParser();
      }
      break;
  }
}

void M365DC::handleFrame(const uint8_t *data, uint8_t len)
{
  if (len < 5) return;

  uint8_t ck0 = data[len - 2];
  uint8_t ck1 = data[len - 1];

  uint16_t crcCalc = m365_crc16(m_len, data, (uint8_t)(len - 2));
  if (((crcCalc & 0xFF) != ck0) || ((crcCalc >> 8) != ck1)) {
    return;
  }

  uint8_t dest = data[0];
  uint8_t type = data[1];

  if (dest == 0x20 && (type == 0x65 || type == 0x64)) {
    uint8_t payloadLen = (uint8_t)(len - 2);

    int tIdx = (m_throttleIdx >= 0) ? m_throttleIdx : 4;
    int bIdx = (m_brakeIdx    >= 0) ? m_brakeIdx    : 5;

    if (tIdx >= 0 && (uint8_t)tIdx < payloadLen) {
      m_last.throttle = data[tIdx];
    }
    if (bIdx >= 0 && (uint8_t)bIdx < payloadLen) {
      m_last.brake = data[bIdx];
    }
    m_last.lastUpdateMs = millis();
  }
}

void M365DC::send2dash(uint8_t battPercent,
                       uint8_t speedKmh,
                       uint8_t driveMode,
                       bool    lightOn,
                       uint8_t errorCode)
{
  (void)speedKmh;
  (void)errorCode;

  if (!m_started || !m_bus) return;

  uint8_t leds = 0;
  if (battPercent >= 100) {
    leds = 5;
  } else {
    leds = battPercent / 20;
    if (leds > 5) leds = 5;
  }

  uint8_t N = lightOn ? 0x64 : 0x00;
  uint8_t B = 0;

  const uint8_t LEN = 6;

  uint8_t body[7];
  uint8_t p = 0;
  body[p++] = 0x21;
  body[p++] = 0x64;
  body[p++] = 0x00;
  body[p++] = driveMode;
  body[p++] = leds;
  body[p++] = N;
  body[p++] = B;

  uint16_t crc = m365_crc16(LEN, body, (uint8_t)p);
  uint8_t ck0 = (uint8_t)(crc & 0xFF);
  uint8_t ck1 = (uint8_t)((crc >> 8) & 0xFF);

  uint8_t frame[2 + 1 + 7 + 2];
  uint8_t f = 0;
  frame[f++] = 0x55;
  frame[f++] = 0xAA;
  frame[f++] = LEN;
  for (uint8_t i = 0; i < p; ++i) {
    frame[f++] = body[i];
  }
  frame[f++] = ck0;
  frame[f++] = ck1;

  m_bus->write(frame, f);
  m_bus->flush();
}
