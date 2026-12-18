#!/usr/bin/env python3
"""NᵏFOCut 上位机最小 USB CDC 通信与官方 DaVinci Resolve Scripting API 桥接示例。

仅用于演示 @NFOCUT 文本协议（PING / DIAG / MODE）收发与官方 Resolve Scripting API
时间轴读取思路，不包含商业版自适应手感调参曲线与私有桌面定制实现。
"""

import argparse
import sys
import time

try:
    import serial
except ImportError:
    serial = None


def send_cmd(ser, cmd: str, wait_s: float = 0.2) -> list[str]:
    """发送一条 @NFOCUT 指令并读取返回协议帧。"""
    line = f"@NFOCUT {cmd.strip()}\n".encode("utf-8")
    ser.write(line)
    ser.flush()
    deadline = time.monotonic() + wait_s
    replies: list[str] = []
    while time.monotonic() < deadline:
        raw = ser.readline()
        if not raw:
            continue
        text = raw.decode("utf-8", errors="ignore").strip()
        if text.startswith("@NFOCUT "):
            replies.append(text)
    return replies


def try_connect_resolve():
    """尝试连接本地官方 DaVinci Resolve Scripting API（未运行则返回 None）。"""
    try:
        import DaVinciResolveScript as dvr  # type: ignore

        resolve = dvr.scriptapp("Resolve")
        if resolve is None:
            return None
        pm = resolve.GetProjectManager()
        proj = pm.GetCurrentProject() if pm else None
        tl = proj.GetCurrentTimeline() if proj else None
        return {"resolve": resolve, "timeline": tl}
    except Exception:
        return None


def main() -> int:
    parser = argparse.ArgumentParser(description="NᵏFOCut CDC 最小通信示例")
    parser.add_argument("--port", required=True, help="串口路径，例如 /dev/cu.usbmodem1101 或 COM3")
    parser.add_argument("--baud", type=int, default=115200, help="波特率（默认 115200）")
    parser.add_argument(
        "--mode",
        choices=["JOG", "SHTL", "SCRL"],
        default=None,
        help="可选：向设备下发飞轮基础触觉模式切换指令",
    )
    args = parser.parse_args()

    if serial is None:
        print("请先安装 pyserial: pip install pyserial", file=sys.stderr)
        return 1

    with serial.Serial(args.port, args.baud, timeout=0.05) as ser:
        print("-> PING:", send_cmd(ser, "PING"))
        print("-> DIAG:", send_cmd(ser, "DIAG"))
        if args.mode:
            print(f"-> MODE {args.mode}:", send_cmd(ser, f"MODE {args.mode}"))

        dvr_ctx = try_connect_resolve()
        if dvr_ctx and dvr_ctx["timeline"]:
            tl = dvr_ctx["timeline"]
            print(f"已连接 DaVinci Resolve 时间线: {tl.GetName()}")
            print(f"当前时间码: {tl.GetCurrentTimecode()}")
        else:
            print("未检测到运行中的 DaVinci Resolve 时间线（仅演示基础 CDC 通信）。")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
