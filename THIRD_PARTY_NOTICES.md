# Third-Party Notices & Credits

The prototype validation and minimal integration architecture of **NᵏFOCut** build upon the following open-source projects and community work. Sincere thanks to all original authors and maintainers:

## 1. Brushless Motor FOC Haptics & Reference Architecture
- **SimpleFOC** (`simplefoc/Arduino-FOC`) — MIT License
  - GitHub: https://github.com/simplefoc/Arduino-FOC
  - Usage: Closed-loop brushless motor angle and torque control on ESP32-S3.
- **SimpleFOCDrivers** (`simplefoc/Arduino-FOC-drivers`) — MIT License
  - GitHub: https://github.com/simplefoc/Arduino-FOC-drivers
  - Usage: `MT6701` magnetic encoder (SSI) driver support.
- **SmartKnob** (`scottbez1/smartknob`) — Apache-2.0 License (software/electronics) / CC BY 4.0 (mechanical)
  - GitHub: https://github.com/scottbez1/smartknob
  - Note: Referenced for the general closed-loop haptic knob concept using a brushless gimbal motor and magnetic encoder.

## 2. Host & NLE Official Scripting Interface
- **DaVinci Resolve Scripting API** (Official Blackmagic Design Scripting API)
  - Note: The host bridge reads the active timeline name, playhead timecode, and editing context via the official local Scripting API and syncs state over USB CDC.

## 3. Standard USB HID Keypad Reference
- **Keyboard_nano** (`Jackadminx/Keyboard_nano`) — MIT License
  - GitHub: https://github.com/Jackadminx/Keyboard_nano
  - Note: Referenced for standard USB HID composite endpoint patterns and key reporting concepts; in this repository, the left-hand mechanical keypad feeds the controller through an abstract input bus.
