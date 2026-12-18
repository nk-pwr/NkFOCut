<p>
  <strong>English</strong> | <a href="./README.zh-CN.md">简体中文</a>
</p>

# NᵏFOCut Minimal Compilable Integration Firmware (ESP32-S3 Demo)

This directory provides a **compilable, host-unit-testable** minimal integration reference showing how to combine on a single `ESP32-S3`:

1. **Core 0**: `SimpleFOC` + `SimpleFOCDrivers` (`MT6701` SSI magnetic encoder) basic torque closed-loop (`JOG` / `SHTL` / `SCRL` textbook formulas);
2. **Core 1**: Pure-C99 hardware-agnostic input stack (`input_bus` + `ec11` + `keymap_hid`) → ESP32-S3 native **Standard USB HID Composite** (Keyboard + Mouse + Consumer Control);
3. **Core 1**: `USBCDC(0)` `@NFOCUT` bidirectional text control protocol (`cdc_proto`) for host liveness checks, diagnostics, and official DaVinci Resolve Scripting API integration.

> **Scope Note**: This demo only covers the minimal integration skeleton and textbook torque formulas; production adaptive haptics, cogging calibration, thermal derating, and private hardware pinouts are excluded.

---

## 1. Run Pure-C99 Host Unit Tests (No Hardware Required)

The 4 core logic modules (`ec11.c` / `input_bus.c` / `keymap_hid.c` / `cdc_proto.c`) have zero Arduino or FreeRTOS dependencies and can be tested directly on macOS / Linux:

```bash
make test
```

## 2. Build the ESP32-S3 Minimal Demo with PlatformIO

1. Open [`src/board_pins_example.h`](./src/board_pins_example.h) and update the GPIO macros to match your bench wiring:
   - To verify **Standard USB HID + `@NFOCUT` CDC** on a bare dev board first, set `DEMO_ENABLE_FOC` to `0`;
   - If you have wired a `4×4` mechanical key matrix, set `DEMO_ENABLE_MATRIX` to `1` and fill in your row/column GPIOs.
2. Build and flash:

```bash
pio run
pio run -t upload
```

> After flashing, your computer will enumerate a Standard USB composite device (Keyboard + Mouse wheel + Media keys) and a USB CDC serial port, ready to test with [`../host/cdc_client_example.py`](../host/cdc_client_example.py).
