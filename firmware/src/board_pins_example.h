// NᵏFOCut 最小可编译 Demo —— 示例引脚与编译开关配置
//
// 注意：本文件为通用 ESP32-S3 开发板演示占位引脚，并非成品量产接线定义。
// 在你自己的桌面原理验证板上烧录前，请按实际连线修改下方 GPIO 编号，
// 并避开 ESP32-S3 的 Strapping / USB / Flash / PSRAM 占用脚。

#ifndef BOARD_PINS_EXAMPLE_H
#define BOARD_PINS_EXAMPLE_H

// 1 = 启用 Core 0 SimpleFOC + MT6701 闭环任务；0 = 纯 USB HID + CDC 协议演示（无需接电机）
#ifndef DEMO_ENABLE_FOC
#define DEMO_ENABLE_FOC 1
#endif

// 1 = 启用本地 4×4 机械键矩阵扫描；0 = 关闭本地矩阵（适合单开发板/仅接电机测试）
#ifndef DEMO_ENABLE_MATRIX
#define DEMO_ENABLE_MATRIX 0
#endif

// ---- SimpleFOC Mini (3PWM + EN) 示例引脚 ----
#define DEMO_PIN_FOC_IN1    10
#define DEMO_PIN_FOC_IN2    11
#define DEMO_PIN_FOC_IN3    12
#define DEMO_PIN_FOC_EN     13
#define DEMO_MOTOR_POLE_PAIRS 7
#define DEMO_MOTOR_PSU_VOLTS  12.0f
#define DEMO_MOTOR_VOLT_LIMIT 2.5f

// ---- MT6701 磁编码器 (HSPI / SSI) 示例引脚 ----
#define DEMO_PIN_ENC_CS     14
#define DEMO_PIN_ENC_SCK    15
#define DEMO_PIN_ENC_MISO   17

// ---- 双 EC11 编码器示例引脚（INPUT_PULLUP，按下接地）----
#define DEMO_PIN_EC1_A      4
#define DEMO_PIN_EC1_B      5
#define DEMO_PIN_EC1_SW     6

#define DEMO_PIN_EC2_A      7
#define DEMO_PIN_EC2_B      8
#define DEMO_PIN_EC2_SW     9

// ---- 可选 4×4 机械轴矩阵示例引脚（行低有效扫描，列 INPUT_PULLUP）----
#define DEMO_MATRIX_ROW_PINS { 38, 39, 40, 41 }
#define DEMO_MATRIX_COL_PINS { 1, 2, 42, 47 }

#endif // BOARD_PINS_EXAMPLE_H
