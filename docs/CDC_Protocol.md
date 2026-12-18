<p>
  <strong>English</strong> | <a href="./上位机CDC控制协议.md">简体中文</a>
</p>

# Host ⇄ ESP32-S3 USB CDC Control Protocol & Unified Input Contract

> **This document specifies the `@NFOCUT` USB CDC text protocol, logical key IDs, and Standard USB HID mapping contract between the host and ESP32-S3 in the NᵏFOCut public minimal demo.**

---

## 1. Physical Layer & Line Framing

- **USB Composite Device**: ESP32-S3 Native USB OTG (`ARDUINO_USB_MODE=0`, `ARDUINO_USB_CDC_ON_BOOT=0`) exposes two standard interfaces simultaneously:
  - **Standard USB HID Composite**: Keyboard (6KRO Boot Report) + Mouse (Vertical/Horizontal wheel) + Consumer Control (Media keys), driver-free across platforms.
  - **USB CDC Virtual Serial Port**: Explicit `USBCDC(0)` (nominal baud `115200`), carrying bidirectional `@NFOCUT` text control frames for host sync and the official **DaVinci Resolve Scripting API** bridge.
- **Frame & Debug Log Isolation**:
  - Every **machine protocol frame** (bidirectional) MUST start with the ASCII prefix **`@NFOCUT `** (note the trailing single space) and end with `\n` (`\r\n` is accepted and `\r` is stripped), with a maximum line length of **128 bytes**.
  - Plain debug logs (e.g. `[boot] ...`, `[foc] ...`, `[hid] ...`) **MUST NOT start with `@`**. Host tools ignore any line not beginning with `@NFOCUT `; the ESP32 parser discards bytes not starting with `@` up to the next `\n`.
  - Lines exceeding 128 bytes without `\n` are treated as malformed; the ESP32 parser drops the line and replies `@NFOCUT ERR OVERFLOW line_too_long` to prevent buffer overrun.

---

## 2. Unified 13-Key Logical IDs & Dual-Source Input Merging

The left-hand 13-key mechanical keypad can enter `input_bus` either via local `4×4` matrix scanning or via an external keypad coprocessor UART bitmap. Each source is independently debounced and then bitwise **`OR`**-merged into a unified 13-bit logical keymap (`bit 0..12`). The external UART source automatically clears to zero after 3 seconds without a frame/heartbeat to prevent stuck keys.

| Logical Key `logical_key_id_t` | Keycap Label | 4×4 Matrix `(row, col)` | External 20-bit Bitmap Index | Profile 0 (`PROFILE=0`) | Profile 1 (`PROFILE=1`, DaVinci Resolve) |
|---|---|---|---|---|---|
| `0` (`LK_7`) | `7` | `(0, 0)` | `4` | `Q` (`0x14`) | `Shift + [` (`MOD_LSHIFT`, `0x2F`) |
| `1` (`LK_8`) | `8` | `(0, 1)` | `5` | `Cmd + Z` (`MOD_LGUI`, `0x1D`) | `Cmd + Z` (`MOD_LGUI`, `0x1D`) |
| `2` (`LK_9`) | `9` | `(0, 2)` | `6` | `W` (`0x1A`) | `Shift + ]` (`MOD_LSHIFT`, `0x30`) |
| `3` (`LK_PLUS`) | `+` (2U vertical) | `(0, 3)` | `7` | `Cmd + B` (`MOD_LGUI`, `0x05`) | `Cmd + \` (`MOD_LGUI`, `0x31`) |
| `4` (`LK_4`) | `4` | `(1, 0)` | `8` | `Cmd + C` (`MOD_LGUI`, `0x06`) | `Cmd + C` (`MOD_LGUI`, `0x06`) |
| `5` (`LK_5`) | `5` (home dot) | `(1, 1)` | `9` | `Alt + K` (`MOD_LALT`, `0x0E`) | `Cmd + [` (`MOD_LGUI`, `0x2F`) |
| `6` (`LK_6`) | `6` | `(1, 2)` | `10` | `Cmd + V` (`MOD_LGUI`, `0x19`) | `Cmd + V` (`MOD_LGUI`, `0x19`) |
| `7` (`LK_1`) | `1` | `(2, 0)` | `12` | `M` (`0x10`) | `M` (`0x10`) |
| `8` (`LK_2`) | `2` | `(2, 1)` | `13` | `N` (`0x11`) | `N` (`0x11`) |
| `9` (`LK_3`) | `3` | `(2, 2)` | `14` | `Ctrl + Cmd + F` (`MOD_LCTRL\|MOD_LGUI`, `0x09`) | `Cmd + F` (`MOD_LGUI`, `0x09`) |
| `10` (`LK_ENTER`) | `Enter` (2U vertical) | `(2, 3)` | `18` | `Backspace` (`0x2A`) | `Shift + Backspace` (`MOD_LSHIFT`, `0x2A`) |
| `11` (`LK_0`) | `0` (2U horizontal) | `(3, 0)` | `16` | `Space` (`0x2C`) | `Space` (`0x2C`) |
| `12` (`LK_DOT`) | `.` | `(3, 2)` | `17` | `Shift + Cmd + Z` (`MOD_LSHIFT\|MOD_LGUI`, `0x1D`) | `Shift + Cmd + Z` (`MOD_LSHIFT\|MOD_LGUI`, `0x1D`) |

> Note: Unmapped matrix positions `(1,3)/(3,1)/(3,3)` and reserved external bitmap bits `0..3/11/15/19` are automatically ignored.

> **USB HID Encoding Convention**: Hex values in the table are standard **USB HID Keyboard/Keypad Page (`0x07`) Usage IDs**. Modifier bitmasks follow the standard Boot Modifier Byte: `MOD_LCTRL=0x01`, `MOD_LSHIFT=0x02`, `MOD_LALT=0x04` (macOS `Option`), `MOD_LGUI=0x08` (macOS `Cmd`). Firmware sends raw `KeyReport`s (`sendReport`) rather than passing HID Usage IDs to ASCII-only `Keyboard.press()`.

---

## 3. Three-Knob Logical Actions & Flywheel Modes (Standard USB HID)

| Logical Input | Action | Default Standard USB HID Behavior |
|---|---|---|
| **Sub-knob 1 (`EC11_1`)** | CW/CCW `±1` step; press `SW` | Rotate: press `MOD_LALT` → `Mouse.move(0, 0, ±1, 0)` → release temporary `MOD_LALT` (timeline zoom); Click: `Shift + Z` (`MOD_LSHIFT`, `0x1D`) |
| **Sub-knob 2 (`EC11_2`)** | CW/CCW `±1` step; optional `SW` | Rotate: `Mouse.move(0, 0, ±1, 0)` (vertical scroll); Click: `Enter` (`0x28`) |
| **Main Flywheel (`FOC + MT6701`)** | Three haptic modes | `JOG`: notched detents, emits `Right` (`0x4F`) / `Left` (`0x50`) per step;<br>`SHTL`: spring-return, emits `L` (`0x0F`) / `J` (`0x0D`) outside deadband and one `K` (`0x0E`) on return to deadband;<br>`SCRL`: viscous damping, emits horizontal scroll `Mouse.move(0, 0, 0, ±1)` per virtual step |

---

## 4. `@NFOCUT` Public Skeleton Command Reference

### 4.1 Downlink Commands (Host → ESP32)

| Command Format | Arguments & Behavior | Success Response |
|---|---|---|
| `@NFOCUT PING` | Liveness check & runtime status query | `@NFOCUT PONG fw=<ver> profile=<0\|1> mode=<JOG\|SHTL\|SCRL> foc=<0\|1> hid=<0\|1>` |
| `@NFOCUT PROFILE <id>` | `<id>` is `0` or `1`; switch active default keymap profile | `@NFOCUT ACK PROFILE <id>` |
| `@NFOCUT MODE <m>` | `<m>` is `JOG`, `SHTL`, or `SCRL`; switch flywheel haptic & HID mode | `@NFOCUT ACK MODE <m>` |
| `@NFOCUT HAPTIC [det=<f>] [fric=<f>] [deg=<f>] [min=<i>] [max=<i>]` | Optional key-value subset: `det` (`0.0..5.0`), `fric` (`0.0..2.0`), `deg` per step (`0.5..45.0`), `min`/`max` logical bounds (`max < min` = infinite rotation) | `@NFOCUT ACK HAPTIC` |
| `@NFOCUT RGB bri=<0..90> [zone=<1..4> r=<0..255> g=<0..255> b=<0..255> \| zone=<1..4> auto=1 \| key=<0..12> r= g= b=]` | `bri`: global brightness cap (clamped `<= 90`); `zone=1..4`: set zone color (`zone=0` is reserved for system status and cannot be overridden); `zone=1..4 auto=1`: restore mode-tracking color; `key=0..12`: per-key backlight color | `@NFOCUT ACK RGB` |
| `@NFOCUT RGBGET` | Query current global brightness, logical zone colors, and per-key overrides | `@NFOCUT RGBSTATE bri=<0..90> z1=<auto\|#rrggbb> z2=<auto\|#rrggbb> z3=<auto\|#rrggbb> z4=#<rrggbb>` (plus `@NFOCUT RGBKEY key=<0..12> color=#<rrggbb>` for any overridden keys) |
| `@NFOCUT KEYMAP key=<0..12> type=<KEY\|WHEEL\|MEDIA> mod=<hex> code=<hex>` | Runtime hot-remap of a logical key's Standard HID action in the active profile (`mod`/`code` in hex) | `@NFOCUT ACK KEYMAP <key>` |
| `@NFOCUT TELEM <0\|1\|2>` | `0`=off (default); `1`=key/encoder events; `2`=high-rate angle/velocity stream | `@NFOCUT ACK TELEM <0\|1\|2>` |
| `@NFOCUT HID <0\|1>` | Master USB HID output enable (default `1`; host can set `0` while tuning) | `@NFOCUT ACK HID <0\|1>` |
| `@NFOCUT DIAG` | Read encoder & FOC closed-loop diagnostic snapshot | `@NFOCUT DIAG foc=<0\|1> mode=<JOG\|SHTL\|SCRL> ang=<deg> vel=<rad/s> pos=<int>` |
| `@NFOCUT REINIT` | Re-initialize encoder and SimpleFOC closed-loop | `@NFOCUT ACK REINIT foc=<0\|1>` |
| `@NFOCUT SAVE` | Save current configuration (skeleton hook for ESP32 `Preferences`/NVS) | `@NFOCUT ACK SAVE` |
| `@NFOCUT RESET` | Restore default keymap, flywheel parameters, RGB state, `TELEM=0`, and `HID=1` (releases held keys) | `@NFOCUT ACK RESET` |

### 4.2 Uplink Responses & Events (ESP32 → Host)

- **Error Response**: `@NFOCUT ERR <cmd_or_stage> <reason>` (e.g. `@NFOCUT ERR MODE invalid_arg`, `@NFOCUT ERR RGB status_zone_reserved`, `@NFOCUT ERR UNKNOWN bad_cmd`).
- **Telemetry Events** (emitted when `TELEM 1` or `TELEM 2` is active):
  - Key state change: `@NFOCUT EVT KEY id=<0..12> state=<0|1> src=<MAT|UART>`
  - Encoder step: `@NFOCUT EVT ENC id=<0|1|2> delta=<-N..+N> pos=<int>` (`id=0`: main flywheel, `1`: `EC11_1`, `2`: `EC11_2`)
  - Encoder switch click: `@NFOCUT EVT ENC id=<1|2> click=1`
  - High-rate motion sample (`TELEM 2` only): `@NFOCUT SMP t=<ms> pos=<int> ang=<deg> vel=<rad/s> tq=<v>`

---

## 5. Logical RGB Zones

> Lighting is organized into 5 logical zones (global brightness hard-clamped to `0..90/255`), decoupling `@NFOCUT RGB` commands from physical LED wiring.

| Zone `zone` | Logical Area | Description |
|---|---|---|
| `0` (`ZONE_STATUS`) | Top Status LEDs (System Reserved) | Hardware readiness, link status, and fault alerts; cannot be overridden by host |
| `1` (`ZONE_FLYWHEEL`) | Main Flywheel Ring | Tracks `JOG` / `SHTL` / `SCRL` mode color by default |
| `2` (`ZONE_EC11_TOP`) | Sub-knob 1 Ring | Steady theme color + rotation feedback pulse |
| `3` (`ZONE_EC11_LEFT`) | Sub-knob 2 Ring | Steady theme color + rotation feedback pulse |
| `4` (`ZONE_KEYS`) | 13-Key Mechanical Backlight | Supports zone-wide color, per-key color, or press feedback |
