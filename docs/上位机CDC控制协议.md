<p>
  <a href="./CDC_Protocol.md">English</a> | <strong>简体中文</strong>
</p>

# 上位机 ⇄ ESP32-S3 USB CDC 控制协议与统一输入接口契约

> **本文件描述 NᵏFOCut 公开最小 Demo 中，上位机与 ESP32-S3 之间的 `@NFOCUT` USB CDC 文本协议、逻辑键位编号与标准 USB HID 映射契约。**

---

## 1. 物理层与行协议约定

- **USB 复合设备形态**：ESP32-S3 原生 USB OTG（`ARDUINO_USB_MODE=0`、`ARDUINO_USB_CDC_ON_BOOT=0`）同时暴露以下标准接口：
  - **标准 USB HID 复合设备**：Keyboard（6KRO Boot Report）+ Mouse（垂直/水平滚轮）+ Consumer Control（媒体键），全平台免驱直出；
  - **USB CDC 虚拟串口**：显式 `USBCDC(0)`（默认波特率标识 `115200`），承载 `@NFOCUT` 双向文本控制帧，用于与上位机及官方 **DaVinci Resolve Scripting API** 桥接脚本同步状态。
- **控制帧与调试日志同路隔离**：
  - 所有**机器协议帧**（双向）必须以 ASCII 前缀 **`@NFOCUT `**（注意末尾一个半角空格）开头，以 `\n`（兼容 `\r\n`，解析时剥离 `\r`）结尾，单行总长 **≤ 128 字节**。
  - 普通调试日志（如 `[boot] ...`、`[foc] ...`、`[hid] ...`）**禁止以 `@` 开头**。上位机读到非 `@NFOCUT ` 开头的行一律视为普通日志忽略；ESP32 侧解析器遇到非 `@` 开头的字节流直接丢弃至下一个 `\n`。
  - 超出 128 字节仍未见 `\n` 的超长行视为损坏帧，ESP32 解析器丢弃整行并回复 `@NFOCUT ERR OVERFLOW line_too_long`，避免缓冲区越界。

---

## 2. 统一 13 键逻辑键号与双输入源合流契约

左区 13 键机械轴键区可通过本地 `4×4` 矩阵扫描或外部键盘协处理器串口位图接入 `input_bus`。两路输入各自独立消抖后按位 **`OR`** 合流至统一的 13 位逻辑键位图（`bit 0..12`），外部串口源 3 秒无心跳/无帧自动超时清零，避免卡键。

| 逻辑键号 `logical_key_id_t` | 面板键名 | 4×4 矩阵 `(row, col)` | 外部 20-bit 位图索引 | 预设 0 (`PROFILE=0`) | 预设 1 (`PROFILE=1`, DaVinci Resolve) |
|---|---|---|---|---|---|
| `0` (`LK_7`) | `7` | `(0, 0)` | `4` | `Q` (`0x14`) | `Shift + [` (`MOD_LSHIFT`, `0x2F`) |
| `1` (`LK_8`) | `8` | `(0, 1)` | `5` | `Cmd + Z` (`MOD_LGUI`, `0x1D`) | `Cmd + Z` (`MOD_LGUI`, `0x1D`) |
| `2` (`LK_9`) | `9` | `(0, 2)` | `6` | `W` (`0x1A`) | `Shift + ]` (`MOD_LSHIFT`, `0x30`) |
| `3` (`LK_PLUS`) | `+` (2U竖) | `(0, 3)` | `7` | `Cmd + B` (`MOD_LGUI`, `0x05`) | `Cmd + \` (`MOD_LGUI`, `0x31`) |
| `4` (`LK_4`) | `4` | `(1, 0)` | `8` | `Cmd + C` (`MOD_LGUI`, `0x06`) | `Cmd + C` (`MOD_LGUI`, `0x06`) |
| `5` (`LK_5`) | `5` (定位点) | `(1, 1)` | `9` | `Alt + K` (`MOD_LALT`, `0x0E`) | `Cmd + [` (`MOD_LGUI`, `0x2F`) |
| `6` (`LK_6`) | `6` | `(1, 2)` | `10` | `Cmd + V` (`MOD_LGUI`, `0x19`) | `Cmd + V` (`MOD_LGUI`, `0x19`) |
| `7` (`LK_1`) | `1` | `(2, 0)` | `12` | `M` (`0x10`) | `M` (`0x10`) |
| `8` (`LK_2`) | `2` | `(2, 1)` | `13` | `N` (`0x11`) | `N` (`0x11`) |
| `9` (`LK_3`) | `3` | `(2, 2)` | `14` | `Ctrl + Cmd + F` (`MOD_LCTRL\|MOD_LGUI`, `0x09`) | `Cmd + F` (`MOD_LGUI`, `0x09`) |
| `10` (`LK_ENTER`) | `Enter` (2U竖) | `(2, 3)` | `18` | `Backspace` (`0x2A`) | `Shift + Backspace` (`MOD_LSHIFT`, `0x2A`) |
| `11` (`LK_0`) | `0` (2U横) | `(3, 0)` | `16` | `Space` (`0x2C`) | `Space` (`0x2C`) |
| `12` (`LK_DOT`) | `.` | `(3, 2)` | `17` | `Shift + Cmd + Z` (`MOD_LSHIFT\|MOD_LGUI`, `0x1D`) | `Shift + Cmd + Z` (`MOD_LSHIFT\|MOD_LGUI`, `0x1D`) |

> 注：未映射的矩阵空位 `(1,3)/(3,1)/(3,3)` 与外部位图保留位 `0..3/11/15/19` 自动忽略。

> **USB HID 编码约定**：表中十六进制均为标准 **USB HID Keyboard/Keypad Page (`0x07`) Usage ID**，修饰键掩码遵循标准 Boot Modifier Byte：`MOD_LCTRL=0x01`、`MOD_LSHIFT=0x02`、`MOD_LALT=0x04`（macOS `Option`）、`MOD_LGUI=0x08`（macOS `Cmd`）。固件统一通过原始 `KeyReport`（`sendReport`）发送，禁止将 HID Usage ID 误传给仅接受 ASCII 的 `Keyboard.press()`。

---

## 3. 三旋钮逻辑动作与飞轮模式约定（标准 USB HID）

| 逻辑输入 | 动作 | 默认标准 USB HID 行为 |
|---|---|---|
| **副旋钮 1 (`EC11_1`)** | 正/反转 `±1` 步；按压 `SW` | 旋转：按下 `MOD_LALT` → `Mouse.move(0, 0, ±1, 0)` → 释放临时 `MOD_LALT`（时间轴缩放）；按压：`Shift + Z` (`MOD_LSHIFT`, `0x1D`) |
| **副旋钮 2 (`EC11_2`)** | 正/反转 `±1` 步；可选按压 `SW` | 旋转：`Mouse.move(0, 0, ±1, 0)`（垂直滚轮选素材/调参）；按压：`Enter` (`0x28`) |
| **主飞轮 (`FOC + MT6701`)** | 三种触觉模式 | `JOG`：棘轮步进，每格发 `Right` (`0x4F`) / `Left` (`0x50`)；<br>`SHTL`：弹簧回中，偏转过死区按正负发 `L` (`0x0F`) / `J` (`0x0D`)，回死区内发一次 `K` (`0x0E`) 暂停；<br>`SCRL`：阻尼滚动，按虚拟步进发水平滚轮 `Mouse.move(0, 0, 0, ±1)` |

---

## 4. `@NFOCUT` 公开骨架指令集规范

### 4.1 下行指令（Host → ESP32）

| 指令格式 | 参数范围与说明 | 成功响应 |
|---|---|---|
| `@NFOCUT PING` | 探活与运行状态查询 | `@NFOCUT PONG fw=<ver> profile=<0\|1> mode=<JOG\|SHTL\|SCRL> foc=<0\|1> hid=<0\|1>` |
| `@NFOCUT PROFILE <id>` | `<id>` 为 `0` 或 `1`；切换当前激活的默认键位预设 | `@NFOCUT ACK PROFILE <id>` |
| `@NFOCUT MODE <m>` | `<m>` 为 `JOG`、`SHTL` 或 `SCRL`；切换飞轮基础触觉与 HID 输出模式 | `@NFOCUT ACK MODE <m>` |
| `@NFOCUT HAPTIC [det=<f>] [fric=<f>] [deg=<f>] [min=<i>] [max=<i>]` | 可选子集键值对：`det` (`0.0..5.0`)、`fric` (`0.0..2.0`)、`deg` 每格角度 (`0.5..45.0`)、`min`/`max` 逻辑边界（`max < min` 表示无限旋转） | `@NFOCUT ACK HAPTIC` |
| `@NFOCUT RGB bri=<0..90> [zone=<1..4> r=<0..255> g=<0..255> b=<0..255> \| zone=<1..4> auto=1 \| key=<0..12> r= g= b=]` | `bri` 为全局亮度上限（硬钳位 `<= 90`）；`zone=1..4` 设置分区颜色（`zone=0` 为系统状态灯保留不可覆盖）；`zone=1..4 auto=1` 恢复模式随动色；`key=0..12` 设置单键背光色 | `@NFOCUT ACK RGB` |
| `@NFOCUT RGBGET` | 查询当前全局亮度、各逻辑分区色与已覆盖的单键背光色 | `@NFOCUT RGBSTATE bri=<0..90> z1=<auto\|#rrggbb> z2=<auto\|#rrggbb> z3=<auto\|#rrggbb> z4=#<rrggbb>`（若有单键覆盖另附 `@NFOCUT RGBKEY key=<0..12> color=#<rrggbb>`） |
| `@NFOCUT KEYMAP key=<0..12> type=<KEY\|WHEEL\|MEDIA> mod=<hex> code=<hex>` | 运行时热修改当前预设下指定逻辑键的标准 HID 动作（`mod`/`code` 为十六进制） | `@NFOCUT ACK KEYMAP <key>` |
| `@NFOCUT TELEM <0\|1\|2>` | `0`=关闭（默认）；`1`=开启按键/旋钮事件上报；`2`=开启高频角度与速度采样 | `@NFOCUT ACK TELEM <0\|1\|2>` |
| `@NFOCUT HID <0\|1>` | 总开关 USB HID 输出（默认 `1` 开启；上位机调参时可临时发 `0` 暂停键鼠发送） | `@NFOCUT ACK HID <0\|1>` |
| `@NFOCUT DIAG` | 读取编码器与 FOC 闭环基础诊断快照 | `@NFOCUT DIAG foc=<0\|1> mode=<JOG\|SHTL\|SCRL> ang=<deg> vel=<rad/s> pos=<int>` |
| `@NFOCUT REINIT` | 重新初始化编码器与 SimpleFOC 基础闭环 | `@NFOCUT ACK REINIT foc=<0\|1>` |
| `@NFOCUT SAVE` | 保存当前配置（Demo 骨架预留钩子，可按需接入 ESP32 `Preferences`/NVS） | `@NFOCUT ACK SAVE` |
| `@NFOCUT RESET` | 恢复默认键位、飞轮参数、RGB 状态、`TELEM=0` 与 `HID=1`（同时释放当前按键） | `@NFOCUT ACK RESET` |

### 4.2 上行响应与事件（ESP32 → Host）

- **错误响应**：`@NFOCUT ERR <cmd_or_stage> <reason>`（例如 `@NFOCUT ERR MODE invalid_arg`、`@NFOCUT ERR RGB status_zone_reserved`、`@NFOCUT ERR UNKNOWN bad_cmd`）。
- **遥测事件**（`TELEM 1` 或 `TELEM 2` 时上报）：
  - 按键变化：`@NFOCUT EVT KEY id=<0..12> state=<0|1> src=<MAT|UART>`
  - 旋钮步进：`@NFOCUT EVT ENC id=<0|1|2> delta=<-N..+N> pos=<int>`（`id=0` 为主飞轮，`1` 为 `EC11_1`，`2` 为 `EC11_2`）
  - 旋钮按压：`@NFOCUT EVT ENC id=<1|2> click=1`
  - 高速运动采样（仅 `TELEM 2`）：`@NFOCUT SMP t=<ms> pos=<int> ang=<deg> vel=<rad/s> tq=<v>`

---

## 5. RGB 分区逻辑索引约定

> 整机灯效按 5 个逻辑分区组织（全局亮度硬限幅 `0..90/255`），上位机通过 `@NFOCUT RGB` 按分区号统一控制，与底层灯珠物理布线解耦。

| 分区 `zone` | 逻辑区域 | 语义说明 |
|---|---|---|
| `0` (`ZONE_STATUS`) | 顶部状态灯（系统保留） | 指示硬件就绪、联机状态与异常报警，上位机不可直接覆盖 |
| `1` (`ZONE_FLYWHEEL`) | 主飞轮灯环 | 随 `JOG` / `SHTL` / `SCRL` 模式切换提示色 |
| `2` (`ZONE_EC11_TOP`) | 副旋钮 1 灯环 | 常亮主题色 + 旋转反馈脉冲 |
| `3` (`ZONE_EC11_LEFT`) | 副旋钮 2 灯环 | 常亮主题色 + 旋转反馈脉冲 |
| `4` (`ZONE_KEYS`) | 13 键机械轴背光 | 支持整区色、单键独立色或按键触发交互反馈 |
