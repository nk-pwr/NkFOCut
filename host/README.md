<p>
  <strong>简体中文</strong> | <a href="./README.en.md">English</a>
</p>

# 上位机通信与 DaVinci Resolve Scripting API 桥接示例（Host Skeleton）

本目录演示上位机如何通过 USB CDC 串口与 **NᵏFOCut** 最小 Demo 固件通信，并通过官方 **DaVinci Resolve Scripting API** 读取当前时间轴上下文：

- [`cdc_client_example.py`](./cdc_client_example.py)：最小 `@NFOCUT` CDC 串口客户端示例（连接、心跳 `PING`、基础诊断 `DIAG`、可选切换飞轮模式 `MODE <JOG|SHTL|SCRL>`、官方 DaVinci Resolve Scripting API 时间轴读取）。

## 依赖安装与运行

```bash
pip install pyserial

# 探活与基础诊断
python3 cdc_client_example.py --port /dev/cu.usbmodem1101

# 同时演示切换飞轮触觉模式（JOG / SHTL / SCRL）
python3 cdc_client_example.py --port /dev/cu.usbmodem1101 --mode SHTL
```

> 若需联动 DaVinci Resolve，请在 DaVinci Resolve 中开启本地外部脚本权限（`Preferences -> System -> General -> External scripting using -> Local`），并将官方 `DaVinciResolveScript` 目录加入 `PYTHONPATH`（例如 macOS 下通常为 `/Library/Application Support/Blackmagic Design/DaVinci Resolve/Developer/Scripting/Modules`）。
