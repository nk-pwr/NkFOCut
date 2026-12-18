<div align="center">

<p>
  <a href="./README.md">简体中文</a> | <strong>English</strong>
</p>

<h1>N<sup>k</sup> FOCut</h1>

<p>
  <strong>ESP32-S3 + SimpleFOC Force-Feedback Jog Wheel · Screenless Compact Video Editing Console (Architecture &amp; Minimal Compilable Integration Layer)</strong>
</p>

<p>
  <a href="./LICENSE"><img src="https://img.shields.io/badge/License-Apache--2.0-blue.svg" alt="License"></a>
  <img src="https://img.shields.io/badge/MCU-ESP32--S3-E7352C.svg?logo=espressif&logoColor=white" alt="ESP32-S3">
  <img src="https://img.shields.io/badge/Motor-SimpleFOC-2ea44f.svg" alt="SimpleFOC">
  <img src="https://img.shields.io/badge/USB-Standard%20HID%20%2B%20CDC-0078D4.svg" alt="USB HID + CDC">
  <img src="https://img.shields.io/badge/NLE-DaVinci%20Resolve%20API-orange.svg" alt="DaVinci Resolve Scripting API">
</p>

<p>
  <a href="#architecture">Architecture</a> •
  <a href="#quickstart">Minimal Demo</a> •
  <a href="#hardware-reference">Hardware Reference</a> •
  <a href="./docs/CDC_Protocol.md">CDC Protocol</a> •
  <a href="./THIRD_PARTY_NOTICES.md">Third-Party Notices</a> •
  <a href="mailto:1993657030@qq.com"><strong>📮 Contact</strong></a>
</p>

<br />

<img src="./assets/hero_nfocut.jpg" alt="NᵏFOCut visual preview" width="100%" />

</div>

<br />

> **Project Scope**: **NᵏFOCut** is an independent personal desktop force-feedback editing console currently in **first-revision prototyping and full-unit validation (not yet in mass production)**. This repository (`Apache-2.0`) provides a **compilable minimal integration demo** showing how to combine a **SimpleFOC brushless force-feedback jog wheel**, a **13-key mechanical keypad + dual EC11 encoders over Standard USB HID**, and the **official DaVinci Resolve Scripting API** on a single ESP32-S3 without blocking.  
> **Non-Public Parts**: As small-batch finished units are planned by the author later, **3D enclosure models, PCB manufacturing files/BOM, proprietary haptic tuning algorithms/parameters, and production-specific details** are not included in this repository.  
> **Contact & Pre-order Interest**: Once prototype assembly and tuning are complete, if you are interested in **pre-ordering a finished unit** or discussing the hardware/software design, feel free to open a GitHub Issue or reach out via Email **`1993657030@qq.com`** or WeChat **`Nagisakaoru_001`**.

---

## ✨ Visual & Interaction Preview

<table>
  <tr>
    <td width="50%" align="center">
      <img src="./assets/detail_workspace.jpg" alt="Compact desktop editing workflow render preview" width="100%" />
      <br />
      <sub><strong>Compact Desktop Editing Workflow (Render Preview)</strong><br />Screenless minimal layout focused on eyes-free timeline control and tactile feedback</sub>
    </td>
    <td width="50%" align="center">
      <img src="./assets/detail_knobs.jpg" alt="Three-knob height step and CNC flywheel visual preview" width="100%" />
      <br />
      <sub><strong>CNC Aluminum Flywheel + Stepped Knobs (Render Preview)</strong><br />Supports JOG / SHTL / SCRL haptic modes and zoned RGB rings</sub>
    </td>
  </tr>
</table>

---

<a id="architecture"></a>
## ⚙️ How It Works

The core engineering challenge of **NᵏFOCut** is running **high-rate closed-loop motor control (>1 kHz, pinned to Core 0)**, **13-key + dual-EC11 debounced scanning**, **low-latency Standard USB HID reporting**, and **host NLE context synchronization** concurrently on a single ESP32-S3 without blocking:

```mermaid
flowchart LR
    subgraph HW["Hardware Input & Actuation"]
        M["FOC Force-Feedback Flywheel<br/>(C2208 + MT6701 SSI)"]
        K["13-Key Mechanical Keypad<br/>(4×4 Matrix / External UART Bitmap)"]
        E["Dual EC11 Encoders"]
    end

    subgraph MCU["ESP32-S3 Dual-Core Integration (Minimal Demo)"]
        C0["Core 0: SimpleFOC Closed-Loop<br/>(JOG / SHTL / SCRL Torque Output)"]
        BUS["Core 1: input_bus / ec11<br/>& keymap_hid Action Mapper"]
        USB["Native USB Composite Device<br/>Standard HID (KB/Mouse/Media) + @NFOCUT CDC"]
    end

    subgraph HOST["Host Bridge"]
        CLI["Python CDC Client<br/>(host/cdc_client_example.py)"]
        NLE["DaVinci Resolve<br/>Official Scripting API"]
    end

    M <--> C0
    C0 <--> BUS
    K --> BUS
    E --> BUS
    BUS --> USB
    USB <-->|"USB CDC @NFOCUT Text Protocol"| CLI <--> NLE
```

### Three-Layer Integration
1. **Core 0 Real-Time Motor Loop**: Uses `SimpleFOC` + `SimpleFOCDrivers` to read the `MT6701` magnetic encoder (SSI) and run basic torque modes (`JOG` detents / `SHTL` spring-return / `SCRL` viscous damping), pinned to Core 0 so USB and key scanning never stall motor control.
2. **Core 1 Unified Input & Standard USB HID**: Hardware-agnostic pure C99 modules ([`input_bus`](./firmware/src/input_bus.h), [`ec11`](./firmware/src/ec11.h), and [`keymap_hid`](./firmware/src/keymap_hid.h)) handle debouncing, Gray-code decoding, and action mapping, driving ESP32-S3 native TinyUSB composite Standard HID (Keyboard + Mouse wheel + Consumer Control) driver-free across OSes.
3. **USB CDC + Official DaVinci Resolve Scripting API**: An isolated `@NFOCUT` text protocol over `USBCDC(0)` (see [`docs/CDC_Protocol.md`](./docs/CDC_Protocol.md)) handles health checks, diagnostics, and flywheel mode switching, while [`host/cdc_client_example.py`](./host/cdc_client_example.py) demonstrates querying active timeline state via Blackmagic Design's official Scripting API.

---

<a id="quickstart"></a>
## 🚀 Quick Start (Minimal Demo Build & Unit Tests)

See [`firmware/README.en.md`](./firmware/README.en.md) and [`host/README.en.md`](./host/README.en.md) for full details:

```bash
# 1. Run pure-C99 core module unit tests on macOS / Linux (no hardware required)
make -C firmware test

# 2. Build the ESP32-S3 minimal integration firmware with PlatformIO
#    (Update board_pins_example.h first to match your wiring)
cd firmware && pio run

# 3. Run the minimal host CDC + DaVinci Resolve API bridge example
pip install pyserial
python3 host/cdc_client_example.py --port /dev/cu.usbmodem1101 --mode JOG
```

---

<a id="hardware-reference"></a>
## 🧩 Hardware Selection & Prototype Reference

<details>
<summary><strong>Expand: Off-the-shelf modules for desktop proof-of-concept (no custom PCB required)</strong></summary>

<br />

To build a benchtop FOC flywheel and software integration prototype, you can use the following off-the-shelf modules (adjust GPIO macros in `firmware/src/board_pins_example.h` to match your wiring):

| Module | Model / Spec | Availability |
|---|---|---|
| **Brushless Motor + Magnetic Encoder** | `C2208-100T` 120KV 7-pole-pair gimbal motor + `MT6701` encoder board | Off-the-shelf assembly |
| **FOC Driver Board** | `SimpleFOC Mini` (`MS8313`, 3PWM + EN) | Off-the-shelf driver board |
| **MCU Dev Board** | `ESP32-S3-N16R8` (Native USB OTG + CDC) | Off-the-shelf dev board |
| **Mechanical Keypad & Encoders** | Any `4×4` matrix 13-key keypad + 2 standard `EC11` rotary encoders | Wired to `input_bus` & `ec11` |

</details>

<details>
<summary><strong>Expand: Repository Structure</strong></summary>

<br />

```text
├── assets/                          # README visual previews
├── docs/
│   ├── CDC_Protocol.md              # @NFOCUT USB CDC protocol & Standard HID mapping (EN)
│   └── 上位机CDC控制协议.md          # @NFOCUT USB CDC protocol & Standard HID mapping (ZH)
├── firmware/
│   ├── README.md                    # Minimal demo build, pin config & unit test guide (ZH)
│   ├── README.en.md                 # Minimal demo build, pin config & unit test guide (EN)
│   ├── platformio.ini               # ESP32-S3 + SimpleFOC minimal build environment
│   ├── pio_usb_fs.py                # Cross-platform FS.h include helper for Arduino-ESP32 USB
│   ├── Makefile                     # Host pure-C99 unit test entry
│   ├── src/                         # main.cpp + board_pins_example.h + 4 pure-C99 core modules
│   └── tests/                       # Host unit tests (ec11 / input_bus / keymap_hid / cdc_proto)
├── host/
│   ├── README.md                    # Host dependencies & Resolve Scripting API setup (ZH)
│   ├── README.en.md                 # Host dependencies & Resolve Scripting API setup (EN)
│   └── cdc_client_example.py        # Minimal @NFOCUT CDC + Resolve timeline bridge example
├── LICENSE                          # Apache License 2.0
├── README.en.md                     # English README
└── THIRD_PARTY_NOTICES.md           # Upstream open-source projects & acknowledgements
```

</details>

---

## 📜 License, Acknowledgements & Contact

- Publicly released files in this repository are licensed under **Apache License 2.0** (see [`LICENSE`](./LICENSE)), permitting study, reference, and derivative development based on the public interfaces. **Trademark and product-name rights to `NᵏFOCut` are not granted.**
- All upstream open-source dependencies and credits are listed in [**`THIRD_PARTY_NOTICES.md`**](./THIRD_PARTY_NOTICES.md).
- For technical discussion, feedback, or pre-order inquiries, please open an Issue or contact: Email **`1993657030@qq.com`**, WeChat **`Nagisakaoru_001`**.
