# Third-Party Notices & Credits（参考与致谢）

**NᵏFOCut** 的原型验证与基础结合层架构站在以下优秀的开源项目与社区经验之上，在此向原作者致以诚挚感谢：

## 1. 无刷电机 FOC 力反馈控制与参考架构
- **SimpleFOC** (`simplefoc/Arduino-FOC`) — MIT License
  - GitHub: https://github.com/simplefoc/Arduino-FOC
  - 用途：ESP32-S3 端无刷电机闭环角度与力矩基础控制。
- **SimpleFOCDrivers** (`simplefoc/Arduino-FOC-drivers`) — MIT License
  - GitHub: https://github.com/simplefoc/Arduino-FOC-drivers
  - 用途：MT6701 磁编码器（SSI）基础驱动支持。
- **SmartKnob** (`scottbez1/smartknob`) — Apache-2.0 License（软件/电子）/ CC BY 4.0（结构）
  - GitHub: https://github.com/scottbez1/smartknob
  - 说明：参考了无刷云台电机 + 磁编码器实现力反馈触觉旋钮的基础闭环架构思路。

## 2. 上位机与剪辑软件官方接口
- **DaVinci Resolve Scripting API**（Blackmagic Design 官方脚本接口）
  - 说明：上位机通过官方本地 Scripting API 读取时间轴名称、播放头时间码与剪辑上下文状态，经 USB CDC 同步给硬件。

## 3. 标准 USB HID 键盘参考
- **Keyboard_nano** (`Jackadminx/Keyboard_nano`) — MIT License
  - GitHub: https://github.com/Jackadminx/Keyboard_nano
  - 说明：参考了标准 USB HID 复合设备端点写法与按键上报思路；本仓库左区独立机械轴键区通过抽象输入总线接入主控。
