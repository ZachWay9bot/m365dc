# m365dc – Xiaomi M365 Dashboard Helper Library

Small Arduino helper library to talk to the **original Xiaomi M365 dashboard / BLE board**
over the 0x55 0xAA UART bus.

Goal is the same as for `mi3dc`:

- you **read** throttle / brake (and optionally a button GPIO) from the dash
- you **send back** a simple status frame (battery, mode, light, beep placeholder)
- you can use it as a building block for VESC bridges, ESC simulators, dash testers, etc.

---

## Protocol – short version

Based on the public docs from the Xiaomi M365 BLE controller replacement projects.

All devices share the same 115200 8N1 bus and talk in 0x55 0xAA frames:

```text
55 AA | LEN | D | T | ...data... | CK0 | CK1
```

- `LEN` = number of bytes starting at message **Type** (`T`) up to and including
  the last data byte
- `D`   = destination (0x20 = BLE→ESC, 0x21 = ESC→BLE, ...)
- `T`   = message type (0x64 / 0x65, 0x23, 0x61...)
- checksum: sum of `LEN` + all bytes starting at `D` up to the last data byte,
  then XOR with `0xFFFF` → result is `CK1:CK0`

Two message layouts matter for this library:

### Default control frame (BLE → ESC)

```text
55 AA 06 20 65 00 04 T B S CK0 CK1
```

- `T` = throttle
- `B` = brake
- `S` = beep confirmation

### X1 request / response pair

**Request (BLE → ESC):**

```text
55 AA 06 20 64 L 04 T B S CK0 CK1
```

**Response (ESC → BLE):**

```text
55 AA 06 21 64 00 D L N B CK0 CK1
```

- `D` = drive mode (0..3)
- `L` = number of battery LEDs on the dash (0..5)
- `N` = night / headlight (`0x00` off, `0x64` on)
- `B` = beep request (0..3, patterns)

In `m365dc v1.0.1` we only care about:

- **RX**: parsing throttle & brake out of the 0x20 0x65 / 0x20 0x64 frames
- **TX**: sending the simple X1 response above (`D`, `L`, `N`, `B`)

The more complex 0x23 info frames (odometer, speed in hex, temperatures, etc.)
are intentionally left out of this first version so the helper stays small.

---

## Hardware / wiring

Typical ESP32 setup:

- `Serial1` is wired to the M365 BLE / dash board:
  - `RX_PIN = 9`  → connect to **M365 TX**
  - `TX_PIN = 8`  → connect to **M365 RX**
- Optional **button** GPIO:
  - `DASH_BTN_PIN = 10` → your own button, active-low with pull-up

On a stock scooter the power button is actually handled inside the BLE board,
so this GPIO is mainly for DIY dashboards / bench setups.

You can change all pins via `M365.begin()` or by redefining the macros
before including the header.

---

## Installation

1. Install the ZIP as an Arduino library:  
   `Sketch → Include Library → Add .ZIP Library…`
2. Include it in your sketch:

   ```cpp
   #include <m365dc.h>
   ```

3. Wire your M365 dash to the ESP32 pins and flash the demo.

---

## API overview

### `M365.begin(...)`

```cpp
M365.begin(Serial1, 9, 8, 10, 115200);
```

- `bus`    – `HardwareSerial` instance (typically `Serial1`)
- `rxPin`  – ESP32 RX pin (goes to M365 TX)
- `txPin`  – ESP32 TX pin (goes to M365 RX)
- `btnPin` – optional button GPIO, active-low (internally uses `INPUT_PULLUP`)
- `baud`   – UART baudrate, 115200 for M365

### `M365.setControlIndices(throttleIdx, brakeIdx)`

Tells the library where in the BLE→ESC payload throttle & brake live.
Defaults (`4` and `5`) match the standard layouts:

```text
55 AA 06 20 65 00 04 T B S CK0 CK1
                    ^ ^
                    | |
                  idx=4, idx=5
```

If you flash some weird custom BLE firmware that shuffles bytes around, you
can fix that here.

### `M365.poll()`

Call this regularly in `loop()`:

```cpp
void loop() {
  M365.poll();
  ...
}
```

It:

- reads bytes from the UART
- parses 0x55 0xAA frames with `LEN` and CRC
- updates the last known `M365DashData`
- reads the button GPIO (if configured)

### `M365DashData GetDashData()` / `M365.getDashData()`

This returns the last dash state the parser has seen:

```cpp
M365DashData d = GetDashData();

// d.throttle     -> raw throttle 0..255
// d.brake        -> raw brake 0..255
// d.button       -> true = button pressed (if wired)
// d.lastUpdateMs -> millis() of the last valid control frame
```

### `send2dash(...)` / `M365.send2dash(...)`

This builds and sends the X1 response frame (`0x21 0x64`) back to the dash:

```cpp
send2dash(battPct, speedKmh, driveMode, lightOn, errorCode);
```

In v1.0.1 the mapping is:

- `battPct`   → mapped to 0..5 LEDs (`L` field)
- `driveMode` → copied directly into `D` (0..3)
- `lightOn`   → `N = 0x64` if `true`, `0x00` otherwise
- `speedKmh`  → currently unused (reserved for future 0x23 helpers)
- `errorCode` → currently unused (reserved for future beep/error helpers)

Wire format on the bus looks like:

```text
55 AA 06 21 64 00 D L N B CK0 CK1
```

---

## Examples

### `M365DC_Demo`

Simple „does the thing even talk?“ sketch:

- initializes `M365` on `Serial1`
- logs throttle / brake / button to `Serial`
- sends a dummy status every **60 ms** (80 %, driveMode=1, light off)

Use this to check wiring + basic protocol before doing anything fancy.

### `M365DC_Tx_MiRXStyle`

Heavier example that mirrors the Mi3 demo logic:

- **RX:**
  - `M365.setControlIndices(4, 5);`
  - uses `GetDashData()` for throttle, brake, button
- **TX:**
  - calls `send2dash(...)` every **60 ms** with:
    - `battPct = 50`
    - `driveMode = g_driveMode` (0..3)
    - `lightOn = g_lightOn` (toggled via button)
- **Button behaviour:**
  - **single short press** → toggle light (`g_lightOn`)
  - **double short press** (within ~350 ms) → cycle `g_driveMode` (0→1→2→3→0)

This is meant as a drop-in playground to later feed real VESC data
instead of the `demoSpeed` / hardcoded battery values.

---

## Typical VESC bridge usage (high level)

Very similar pattern to `mi3dc`:

```cpp
void loop() {
  M365.poll();      // read and parse dash frames
  getVescData();    // your VESC telemetry

  M365DashData d = GetDashData();

  // Map d.throttle / d.brake to VESC current / brake commands here
  // ...

  // Send some basic status back to the dash
  send2dash(
    batteryPercentFromVesc,
    speedFromVescKmh,   // currently unused in the lib
    currentDriveMode,
    lightOnState,
    errorByte           // currently unused
  );
}
```

The library only handles the M365 bus protocol, not the VESC side.
So you keep everything modular and can reuse `m365dc` in other projects.

---

## License

MIT License – same as the rest of your Zachway scooter tooling.

See [`LICENSE`](LICENSE) for the full text.
