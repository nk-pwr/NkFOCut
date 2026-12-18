<div align="center">

<p>
  <a href="./README.md">English</a> | <strong>简体中文</strong>
</p>

<h1>N<sup>k</sup> FOCut</h1>

<p>
  <strong>ESP32-S3 + SimpleFOC 力反馈飞轮 · 无屏紧凑视频剪辑控台（技术架构与最小可编译结合层）</strong>
</p>

<p>
  <a href="./LICENSE"><img src="https://img.shields.io/badge/License-Apache--2.0-blue.svg" alt="License"></a>
  <img src="https://img.shields.io/badge/MCU-ESP32--S3-E7352C.svg?logo=espressif&logoColor=white" alt="ESP32-S3">
  <img src="https://img.shields.io/badge/Motor-SimpleFOC-2ea44f.svg" alt="SimpleFOC">
  <img src="https://img.shields.io/badge/USB-Standard%20HID%20%2B%20CDC-0078D4.svg" alt="USB HID + CDC">
  <img src="https://img.shields.io/badge/NLE-DaVinci%20Resolve%20API-orange.svg" alt="DaVinci Resolve Scripting API">
</p>

<p>
  <a href="#architecture">技术架构</a> •
  <a href="#quickstart">最小 Demo</a> •
  <a href="#hardware-reference">原型参考</a> •
  <a href="./docs/上位机CDC控制协议.md">CDC 协议</a> •
  <a href="./THIRD_PARTY_NOTICES.md">致谢与引用</a> •
  <a href="mailto:1993657030@qq.com"><strong>📮 联系作者</strong></a>
</p>

<br />

<img src="./assets/hero_nfocut.jpg" alt="NᵏFOCut 外观视觉预览" width="100%" />

</div>

<br />

> **项目说明**：**NᵏFOCut** 是由作者个人独立设计开发的桌面力反馈剪辑控台，目前处于**首版打样与整机验证阶段（暂未批量生产）**。本仓库（`Apache-2.0`）提供一套**可编译的最小结合层 Demo**，分享如何将「**SimpleFOC 无刷力反馈飞轮** + **13 键机械轴与双 EC11 标准 USB HID** + **官方 DaVinci Resolve Scripting API 上位机桥接**」低延迟地整合在同一颗 ESP32-S3 上。  
> **未公开部分**：由于后期计划由作者个人小批量制作与售卖成品，**3D 结构模型、PCB 生产文件与 BOM、核心手感反馈调教算法与参数、整机深度定制细节**暂不公开。  
> **交流与预定**：等样机装调完成后，如果你对成品感兴趣想**提前预定**，或者对软硬件实现有想法想**一起探讨交流**，欢迎提 GitHub Issue、发邮件或加微信联系我：邮箱 **`1993657030@qq.com`**，微信 **`Nagisakaoru_001`**。

---

## ✨ 外观与交互预览

<table>
  <tr>
    <td width="50%" align="center">
      <img src="./assets/detail_workspace.jpg" alt="桌面剪辑工作流渲染预览" width="100%" />
      <br />
      <sub><strong>紧凑桌面剪辑工作流（渲染预览）</strong><br />无屏极简交互，专注时间轴盲操与手感反馈</sub>
    </td>
    <td width="50%" align="center">
      <img src="./assets/detail_knobs.jpg" alt="三旋钮高度阶梯与 CNC 飞轮视觉预览" width="100%" />
      <br />
      <sub><strong>CNC 铝合金飞轮 + 三旋钮阶梯（渲染预览）</strong><br />支持 JOG / SHTL / SCRL 多模式触觉与分区灯环</sub>
    </td>
  </tr>
</table>

---

<a id="architecture"></a>
## ⚙️ 它是怎么实现的？

NᵏFOCut 的核心工程问题在于：如何让**高刷新率电机闭环控制（>1 kHz，双核隔离运行）**、**13 键与双 EC11 消抖采样**、**标准 USB HID 低延迟上报**以及**宿主机剪辑软件状态同步**在同一颗 ESP32-S3 上互不阻塞地协同工作：

```mermaid
flowchart LR
    subgraph HW["硬件输入与执行层"]
        M["FOC 力反馈飞轮<br/>(C2208 + MT6701 SSI)"]
        K["13 键机械轴键区<br/>(4×4 矩阵 / 外部串口位图)"]
        E["双 EC11 编码器"]
    end

    subgraph MCU["ESP32-S3 双核结合层 (最小 Demo)"]
        C0["Core 0: SimpleFOC 基础闭环<br/>(JOG / SHTL / SCRL 力矩输出)"]
        BUS["Core 1: input_bus / ec11<br/>& keymap_hid 动作映射"]
        USB["原生 USB 复合设备<br/>标准 HID (键/鼠/媒体) + @NFOCUT CDC"]
    end

    subgraph HOST["宿主机桥接层"]
        CLI["Python CDC 客户端<br/>(host/cdc_client_example.py)"]
        NLE["DaVinci Resolve<br/>官方 Scripting API"]
    end

    M <--> C0
    C0 <--> BUS
    K --> BUS
    E --> BUS
    BUS --> USB
    USB <-->|"USB CDC @NFOCUT 文本协议"| CLI <--> NLE
```

### 三大模块如何结合？
1. **Core 0 实时电机闭环**：基于 `SimpleFOC` + `SimpleFOCDrivers` 跑通 `MT6701` 磁编码器（SSI）角度读取与基础力矩闭环（`JOG` 棘轮 / `SHTL` 回中 / `SCRL` 阻尼），独立钉在 Core 0 运行，不被 USB 与按键扫描阻塞。
2. **Core 1 统一输入与标准 USB HID**：通过纯 C99、与硬件解耦的 [`input_bus`](./firmware/src/input_bus.h)、[`ec11`](./firmware/src/ec11.h) 与 [`keymap_hid`](./firmware/src/keymap_hid.h) 完成消抖、格雷码解码与动作映射，直接走 ESP32-S3 原生 TinyUSB 复合标准 HID（键盘 + 鼠标滚轮 + 媒体键），全平台免驱。
3. **USB CDC + 官方 DaVinci Resolve Scripting API**：通过同路隔离的 `@NFOCUT` 文本协议（见 [`docs/上位机CDC控制协议.md`](./docs/上位机CDC控制协议.md)）完成探活、诊断查询与飞轮模式切换，并演示如何接入黑魔方官方 Scripting API 读取当前时间线状态（见 [`host/cdc_client_example.py`](./host/cdc_client_example.py)）。

---

<a id="quickstart"></a>
## 🚀 快速开始（最小 Demo 编译与单测）

详细说明请查阅 [`firmware/README.zh-CN.md`](./firmware/README.zh-CN.md) 与 [`host/README.zh-CN.md`](./host/README.zh-CN.md)：

```bash
# 1. 在 macOS / Linux 宿主机运行纯 C99 核心模块单元测试（免硬件）
make -C firmware test

# 2. 使用 PlatformIO 编译 ESP32-S3 最小结合层固件（请先按你的连线修改 board_pins_example.h）
cd firmware && pio run

# 3. 运行上位机最小 CDC + DaVinci Resolve API 通信示例
pip install pyserial
python3 host/cdc_client_example.py --port /dev/cu.usbmodem1101 --mode JOG
```

---

<a id="hardware-reference"></a>
## 🧩 硬件选型与原型参考

<details>
<summary><strong>点击展开：桌面原理验证参考成品模块（无需自画驱动板）</strong></summary>

<br />

如仅需在桌面搭建基础 FOC 力反馈飞轮与软件联调原型，可参考以下市售通用模块（请根据你自己的开发板在 `firmware/src/board_pins_example.h` 中配置实际引脚）：

| 模块 | 型号 / 规格 | 获取方式 |
|---|---|---|
| **无刷电机 + 磁编码器总成** | `C2208-100T` 120KV 7 极对无刷云台电机 + `MT6701` 磁编码器板 | 市售通用成品总成 |
| **FOC 驱动成品板** | `SimpleFOC Mini`（`MS8313`，3PWM + EN） | 市售通用成品驱动板 |
| **主控开发板** | `ESP32-S3-N16R8`（原生 USB OTG + CDC） | 市售通用开发板 |
| **机械轴键区与旋钮** | 任意 `4×4` 矩阵 13 键机械轴板 + 2 颗标准 `EC11` 旋转编码器 | 接入 `input_bus` 与 `ec11` |

</details>

<details>
<summary><strong>点击展开：仓库目录结构</strong></summary>

<br />

```text
├── assets/                          # README 展示预览图
├── docs/
│   ├── CDC_Protocol.md              # @NFOCUT 跨端 USB CDC 协议与标准 HID 映射契约（英文）
│   └── 上位机CDC控制协议.md          # @NFOCUT 跨端 USB CDC 协议与标准 HID 映射契约（中文）
├── firmware/
│   ├── README.md                    # 最小 Demo 编译、示例引脚配置与单测指南（英文）
│   ├── README.zh-CN.md              # 最小 Demo 编译、示例引脚配置与单测指南（中文）
│   ├── platformio.ini               # ESP32-S3 + SimpleFOC 最小可编译环境配置
│   ├── pio_usb_fs.py                # 跨平台补齐 Arduino-ESP32 USB 库 FS 头文件脚本
│   ├── Makefile                     # 宿主机纯 C99 单元测试入口
│   ├── src/                         # main.cpp + board_pins_example.h + 4 个纯 C99 核心模块
│   └── tests/                       # 宿主机单元测试（ec11 / input_bus / keymap_hid / cdc_proto）
├── host/
│   ├── README.md                    # 上位机依赖与 Resolve Scripting API 配置说明（英文）
│   ├── README.zh-CN.md              # 上位机依赖与 Resolve Scripting API 配置说明（中文）
│   └── cdc_client_example.py        # 最小 @NFOCUT CDC 收发与 Resolve 时间线联动示例
├── LICENSE                          # Apache License 2.0
├── README.md                        # 英文首页
└── THIRD_PARTY_NOTICES.md           # 上游开源项目与致谢清单
```

</details>

---

## 📜 开源协议、致谢与联系

- 本仓库公开内容采用 **Apache License 2.0**（见 [`LICENSE`](./LICENSE)），允许学习、参考与基于公开接口的二次开发，**不授予 `NᵏFOCut` 商标与产品名称使用权**。
- 所有上游开源依赖与致谢完整列于 [**`THIRD_PARTY_NOTICES.md`**](./THIRD_PARTY_NOTICES.md)。
- 交流、技术探讨或成品发售/预定意向，欢迎提 Issue 或联系作者：邮箱 **`1993657030@qq.com`**，微信 **`Nagisakaoru_001`**。
