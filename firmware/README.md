<p>
  <strong>简体中文</strong> | <a href="./README.en.md">English</a>
</p>

# NᵏFOCut 最小可编译结合层固件（ESP32-S3 Demo）

本目录提供一套**可编译、可做宿主机单测**的最小结合层参考工程，用于展示如何在一颗 `ESP32-S3` 上同时整合：

1. **Core 0**：`SimpleFOC` + `SimpleFOCDrivers`（`MT6701` SSI 磁编码器）基础力矩闭环（`JOG` / `SHTL` / `SCRL` 基础演示公式）；
2. **Core 1**：纯 C99 硬件解耦输入栈（`input_bus` + `ec11` + `keymap_hid`）→ ESP32-S3 原生 **标准 USB HID 复合设备**（Keyboard + Mouse + Consumer Control）；
3. **Core 1**：`USBCDC(0)` `@NFOCUT` 双向文本控制协议（`cdc_proto`），用于上位机探活、诊断与官方 DaVinci Resolve Scripting API 联动。

> **边界说明**：本 Demo 仅包含基础结合层骨架与教科书级力矩演示，不包含量产版自适应手感算法、齿槽补偿标定、温升保护调教及私有硬件接线定义。

---

## 1. 免硬件运行宿主机 C99 单元测试

4 个核心逻辑模块（`ec11.c` / `input_bus.c` / `keymap_hid.c` / `cdc_proto.c`）完全不依赖 Arduino 或 FreeRTOS，可直接在 macOS / Linux 上验证：

```bash
make test
```

## 2. 使用 PlatformIO 编译 ESP32-S3 最小 Demo

1. 先打开 [`src/board_pins_example.h`](./src/board_pins_example.h)，按你的桌面开发板实际接线修改 GPIO 宏；
   - 如果你只想先在空开发板上验证 **标准 USB HID + `@NFOCUT` CDC 协议**，可把 `DEMO_ENABLE_FOC` 改为 `0`；
   - 如果你已接好 `4×4` 机械键矩阵，把 `DEMO_ENABLE_MATRIX` 改为 `1` 并填入你的行/列引脚。
2. 执行编译与烧录：

```bash
pio run
pio run -t upload
```

> 烧录后电脑端会自动识别为一个标准 USB 复合设备（键盘 + 鼠标滚轮 + 媒体键）以及一个 USB CDC 虚拟串口，可用 [`../host/cdc_client_example.py`](../host/cdc_client_example.py) 立即测试通信。
