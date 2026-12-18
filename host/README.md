<p>
  <strong>English</strong> | <a href="./README.zh-CN.md">简体中文</a>
</p>

# Host Communication & DaVinci Resolve Scripting API Bridge (Host Skeleton)

This directory demonstrates how a host application communicates with the **NᵏFOCut** minimal demo firmware over USB CDC and reads active timeline context via the official **DaVinci Resolve Scripting API**:

- [`cdc_client_example.py`](./cdc_client_example.py): Minimal `@NFOCUT` CDC serial client example (connect, `PING` heartbeat, `DIAG` diagnostics, optional flywheel `MODE <JOG|SHTL|SCRL>` switching, and official DaVinci Resolve Scripting API timeline query).

## Dependencies & Usage

```bash
pip install pyserial

# Liveness check & basic diagnostics
python3 cdc_client_example.py --port /dev/cu.usbmodem1101

# Also switch the flywheel haptic mode (JOG / SHTL / SCRL)
python3 cdc_client_example.py --port /dev/cu.usbmodem1101 --mode SHTL
```

> To connect with DaVinci Resolve, enable local external scripting in DaVinci Resolve (`Preferences -> System -> General -> External scripting using -> Local`) and add the official `DaVinciResolveScript` directory to `PYTHONPATH` (typically `/Library/Application Support/Blackmagic Design/DaVinci Resolve/Developer/Scripting/Modules` on macOS).
