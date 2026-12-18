// Nᵏ FOCut 最小可编译结合层 Demo（ESP32-S3 + SimpleFOC + 标准 USB HID + @NFOCUT CDC）
//
// 本文件演示如何在一颗 ESP32-S3 上将三块能力低延迟结合起来：
//   1. Core 0：SimpleFOC + MT6701 (SSI) 基础力矩闭环（JOG / SHTL / SCRL 基础演示模型）
//   2. Core 1：input_bus (13 键) + ec11 (双编码器) + keymap_hid -> 标准 TinyUSB HID (键/鼠/媒体)
//   3. Core 1：USBCDC(0) @NFOCUT 文本协议收发，供上位机及 DaVinci Resolve Scripting API 联动
//
// 说明：本 Demo 仅包含基础力矩示意与架构结合骨架，不包含成品版自适应手感、
// 齿槽补偿标定、温升保护算法及私有硬件映射。

#include <Arduino.h>
#include <FS.h>
#include <SPI.h>
#include <math.h>
#include <string.h>

#include "USB.h"
#include "USBCDC.h"
#include "USBHIDConsumerControl.h"
#include "USBHIDKeyboard.h"
#include "USBHIDMouse.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "board_pins_example.h"
#include "cdc_proto.h"
#include "ec11.h"
#include "input_bus.h"
#include "keymap_hid.h"

#if DEMO_ENABLE_FOC
#include <SimpleFOC.h>
#include "encoders/mt6701/MagneticSensorMT6701SSI.h"
#endif

#if !defined(ARDUINO_USB_MODE) || (ARDUINO_USB_MODE == 1)
#error "本最小 Demo 需要 ESP32-S3 原生 USB OTG 模式：请在 build_flags 中设置 -DARDUINO_USB_MODE=0"
#endif

#define DEMO_FW_VERSION "0.1.0-demo"

// 每拍 loop() 从 USB CDC 最多读取的字节上限，防止主机灌包拖慢按键与编码器扫描周期
static constexpr size_t kMaxCdcBytesPerLoop = 256u;

// ---- 原生 USB 复合设备实例（标准 HID + USB CDC）----
static USBCDC                  DemoCDC(0);
static USBHIDKeyboard          DemoKeyboard;
static USBHIDMouse             DemoMouse;
static USBHIDConsumerControl   DemoConsumer;

// ---- 跨核共享的飞轮参数与实时快照（Core 0 写快照 / Core 1 读快照并下发参数）----
struct FocSharedParams {
  uint8_t mode;            // flywheel_mode_t: 0=JOG 1=SHTL 2=SCRL
  float   detent_strength; // JOG/SHTL 基础比例增益
  float   friction_gain;   // SCRL 基础粘性阻尼系数
  float   step_deg;        // 每格步距（度）
  int32_t min_pos;         // 逻辑位置下限（max < min 表示无限旋转）
  int32_t max_pos;         // 逻辑位置上限
  bool    reinit_request;  // 触发重新初始化标志
};

struct FocSnapshot {
  bool    ready;
  float   angle_rad;       // 连续多圈累计机械角（SimpleFOC shaft_angle）
  float   velocity_rad_s;
  float   torque_cmd;
  float   spring_anchor;
  int32_t detent_pos;
  uint32_t epoch;          // 重锚点代数（模式切换 / REINIT / HAPTIC deg、min、max 变化时 +1）
};

static portMUX_TYPE    g_foc_mux = portMUX_INITIALIZER_UNLOCKED;
static FocSharedParams g_foc_params = {
  (uint8_t)FLYWHEEL_JOG, 1.2f, 0.08f, 15.0f, 0, -1, false
};
static FocSnapshot     g_foc_snap = { false, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0u };

// ---- Core 1 输入/协议/灯光逻辑状态 ----
static input_bus_t    g_input;
static ec11_t         g_ec1;
static ec11_t         g_ec2;
static keymap_state_t g_keymap;
static cdc_parser_t   g_cdc_parser;

static uint8_t  g_hid_enabled = 1u;
static uint8_t  g_telem_level = 0u;
static int32_t  g_ec1_pos = 0;
static int32_t  g_ec2_pos = 0;
static bool     g_fw_pos_valid = false;
static int32_t  g_fw_last_pos = 0;
static uint16_t g_held_mask = 0u;
static hid_action_t g_held_actions[LK_COUNT];

// 逻辑 RGB 状态缓存（支持分区色与 13 颗单键独立背光契约，解耦底层物理灯珠布线）
struct DemoRgbState {
  uint8_t bri;
  bool    zone_custom[5];
  uint8_t zone_r[5], zone_g[5], zone_b[5];
  bool    key_custom[LK_COUNT];
  uint8_t key_r[LK_COUNT], key_g[LK_COUNT], key_b[LK_COUNT];
};
static DemoRgbState g_rgb;

static void rgb_state_reset(void) {
  memset(&g_rgb, 0, sizeof(g_rgb));
  g_rgb.bri = 45u;
}

static const char *mode_to_str(uint8_t m) {
  if (m == (uint8_t)FLYWHEEL_SHTL) return "SHTL";
  if (m == (uint8_t)FLYWHEEL_SCRL) return "SCRL";
  return "JOG";
}

#if DEMO_ENABLE_FOC
static SPIClass                g_enc_spi(HSPI);
static MagneticSensorMT6701SSI g_encoder(DEMO_PIN_ENC_CS);
static BLDCDriver3PWM          g_driver(DEMO_PIN_FOC_IN1, DEMO_PIN_FOC_IN2, DEMO_PIN_FOC_IN3, DEMO_PIN_FOC_EN);
static BLDCMotor               g_motor(DEMO_MOTOR_POLE_PAIRS);

static bool foc_init_once(void) {
  g_enc_spi.begin(DEMO_PIN_ENC_SCK, DEMO_PIN_ENC_MISO, -1, DEMO_PIN_ENC_CS);
  g_encoder.init(&g_enc_spi);
  g_motor.linkSensor(&g_encoder);

  g_driver.voltage_power_supply = DEMO_MOTOR_PSU_VOLTS;
  g_driver.voltage_limit        = DEMO_MOTOR_VOLT_LIMIT;
  if (!g_driver.init()) {
    return false;
  }
  g_motor.linkDriver(&g_driver);

  g_motor.torque_controller    = TorqueControlType::voltage;
  g_motor.controller           = MotionControlType::torque;
  g_motor.voltage_limit        = DEMO_MOTOR_VOLT_LIMIT;
  g_motor.voltage_sensor_align = 1.5f;

  if (!g_motor.init()) {
    return false;
  }
  if (!g_motor.initFOC()) {
    return false;
  }
  // 跑一拍 loopFOC() 以用同源的连续累计 shaft_angle 初始化基准，避免零偏/方向差
  g_motor.loopFOC();
  return true;
}

// Core 0 实时闭环任务：仅演示 SimpleFOC 基础三模式力矩模型
static void foc_task_loop(void *arg) {
  (void)arg;
  bool ready = foc_init_once();
  float anchor = ready ? g_motor.shaft_angle : 0.0f;
  uint8_t prev_mode = (uint8_t)FLYWHEEL_JOG;
  uint32_t iter = 0;
  uint32_t reanchor_epoch = 1u;
  float    prev_step_deg = 15.0f;
  int32_t  prev_min = 0, prev_max = -1;

  for (;;) {
    FocSharedParams p;
    bool need_reinit = false;
    portENTER_CRITICAL(&g_foc_mux);
    p = g_foc_params;
    if (g_foc_params.reinit_request) {
      g_foc_params.reinit_request = false;
      need_reinit = true;
    }
    portEXIT_CRITICAL(&g_foc_mux);

    if (need_reinit) {
      ready = foc_init_once();
      anchor = ready ? g_motor.shaft_angle : 0.0f;
      reanchor_epoch++;
    }

    if (!ready) {
      portENTER_CRITICAL(&g_foc_mux);
      g_foc_snap.ready = false;
      portEXIT_CRITICAL(&g_foc_mux);
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }

    g_motor.loopFOC();
    const float angle = g_motor.shaft_angle;
    const float vel   = g_motor.shaft_velocity;

    if (p.mode != prev_mode) {
      anchor = angle;
      prev_mode = p.mode;
      reanchor_epoch++;
    }
    if (p.step_deg != prev_step_deg || p.min_pos != prev_min || p.max_pos != prev_max) {
      prev_step_deg = p.step_deg;
      prev_min = p.min_pos;
      prev_max = p.max_pos;
      reanchor_epoch++;
    }

    const float step_rad = (p.step_deg > 0.5f ? p.step_deg : 15.0f) * 0.0174532925f;
    int32_t pos = (int32_t)lroundf((angle - anchor) / step_rad);
    if (p.max_pos >= p.min_pos) {
      if (pos < p.min_pos) pos = p.min_pos;
      if (pos > p.max_pos) pos = p.max_pos;
    }

    // 教科书级基础力矩公式（仅作结合层闭环示意）
    float tq = 0.0f;
    if (p.mode == (uint8_t)FLYWHEEL_JOG) {
      const float target = anchor + (float)pos * step_rad;
      tq = (target - angle) * p.detent_strength - vel * 0.02f;
    } else if (p.mode == (uint8_t)FLYWHEEL_SHTL) {
      tq = (anchor - angle) * p.detent_strength - vel * 0.03f;
    } else {
      tq = -vel * p.friction_gain;
    }

    if (tq > DEMO_MOTOR_VOLT_LIMIT)  tq = DEMO_MOTOR_VOLT_LIMIT;
    if (tq < -DEMO_MOTOR_VOLT_LIMIT) tq = -DEMO_MOTOR_VOLT_LIMIT;
    g_motor.move(tq);

    portENTER_CRITICAL(&g_foc_mux);
    g_foc_snap.ready          = true;
    g_foc_snap.angle_rad      = angle;
    g_foc_snap.velocity_rad_s = vel;
    g_foc_snap.torque_cmd     = tq;
    g_foc_snap.spring_anchor  = anchor;
    g_foc_snap.detent_pos     = pos;
    g_foc_snap.epoch          = reanchor_epoch;
    portEXIT_CRITICAL(&g_foc_mux);

    // 周期性让出 IDLE0 避免任务看门狗复位，同时维持 >1 kHz 刷新率
    if ((++iter & 0x0Fu) == 0u) {
      vTaskDelay(1);
    }
  }
}
#endif

// ---- 标准 USB HID 报告发送 ----
static void build_base_key_report(KeyReport *rep) {
  memset(rep, 0, sizeof(*rep));
  int slot = 0;
  for (int id = 0; id < LK_COUNT; id++) {
    if (!(g_held_mask & (uint16_t)(1u << id))) continue;
    const hid_action_t &a = g_held_actions[id];
    if (a.type != (uint8_t)HID_ACT_KEY_CHORD) continue;
    rep->modifiers |= a.modifiers;
    if (a.code != 0u && a.code <= 0xFFu && slot < 6) {
      rep->keys[slot++] = (uint8_t)a.code;
    }
  }
}

static void send_base_key_report(void) {
  if (!g_hid_enabled) return;
  KeyReport rep;
  build_base_key_report(&rep);
  DemoKeyboard.sendReport(&rep);
}

static void send_empty_key_report(void) {
  KeyReport empty_rep;
  memset(&empty_rep, 0, sizeof(empty_rep));
  DemoKeyboard.sendReport(&empty_rep);
}

static void emit_tap_action(const hid_action_t &act) {
  if (!g_hid_enabled || act.type == (uint8_t)HID_ACT_NONE) return;

  if (act.type == (uint8_t)HID_ACT_KEY_CHORD) {
    KeyReport base;
    build_base_key_report(&base);
    KeyReport tap = base;
    tap.modifiers |= act.modifiers;
    if (act.code != 0u && act.code <= 0xFFu) {
      const uint8_t kc = (uint8_t)act.code;
      bool placed = false;
      for (int i = 0; i < 6; i++) {
        if (tap.keys[i] == kc || tap.keys[i] == 0u) {
          tap.keys[i] = kc;
          placed = true;
          break;
        }
      }
      // 6KRO 槽位已满时临时借用最后一槽发送点按，4 ms 后立即恢复 base 长按报告
      if (!placed) {
        tap.keys[5] = kc;
      }
    }
    DemoKeyboard.sendReport(&tap);
    delay(4);
    DemoKeyboard.sendReport(&base);
  } else if (act.type == (uint8_t)HID_ACT_MOUSE_WHEEL) {
    if (act.modifiers != 0u) {
      KeyReport base;
      build_base_key_report(&base);
      KeyReport mod_rep = base;
      mod_rep.modifiers |= act.modifiers;
      DemoKeyboard.sendReport(&mod_rep);
      delay(2);
      DemoMouse.move(0, 0, act.wheel, act.pan);
      delay(2);
      DemoKeyboard.sendReport(&base);
    } else {
      DemoMouse.move(0, 0, act.wheel, act.pan);
    }
  } else if (act.type == (uint8_t)HID_ACT_CONSUMER) {
    DemoConsumer.press(act.code);
    delay(4);
    DemoConsumer.release();
  }
}

// ---- 可选本地 4×4 矩阵扫描 ----
#if DEMO_ENABLE_MATRIX
static const int kRowPins[4] = DEMO_MATRIX_ROW_PINS;
static const int kColPins[4] = DEMO_MATRIX_COL_PINS;

static void matrix_hw_init(void) {
  for (int r = 0; r < 4; r++) {
    pinMode(kRowPins[r], OUTPUT);
    digitalWrite(kRowPins[r], HIGH);
  }
  for (int c = 0; c < 4; c++) {
    pinMode(kColPins[c], INPUT_PULLUP);
  }
}

static uint16_t matrix_hw_scan(void) {
  uint16_t bits = 0;
  for (int r = 0; r < 4; r++) {
    digitalWrite(kRowPins[r], LOW);
    delayMicroseconds(20);
    for (int c = 0; c < 4; c++) {
      if (digitalRead(kColPins[c]) == LOW) {
        bits |= (uint16_t)(1u << (r * 4 + c));
      }
    }
    digitalWrite(kRowPins[r], HIGH);
  }
  return bits;
}
#endif

// ---- @NFOCUT CDC 指令分发 ----
static void format_zone_color(char *out, size_t n, uint8_t z) {
  if (!g_rgb.zone_custom[z]) {
    snprintf(out, n, "auto");
  } else {
    snprintf(out, n, "#%02x%02x%02x", g_rgb.zone_r[z], g_rgb.zone_g[z], g_rgb.zone_b[z]);
  }
}

static void handle_cdc_cmd(const cdc_cmd_t &cmd) {
  FocSnapshot snap;
  FocSharedParams params;
  portENTER_CRITICAL(&g_foc_mux);
  snap   = g_foc_snap;
  params = g_foc_params;
  portEXIT_CRITICAL(&g_foc_mux);

  switch ((cdc_cmd_type_t)cmd.type) {
    case CDC_CMD_PING:
      DemoCDC.printf("@NFOCUT PONG fw=%s profile=%u mode=%s foc=%u hid=%u\n",
                     DEMO_FW_VERSION, (unsigned)g_keymap.profile,
                     mode_to_str(params.mode), snap.ready ? 1u : 0u,
                     (unsigned)g_hid_enabled);
      break;

    case CDC_CMD_PROFILE:
      keymap_set_profile(&g_keymap, cmd.profile);
      DemoCDC.printf("@NFOCUT ACK PROFILE %u\n", (unsigned)g_keymap.profile);
      break;

    case CDC_CMD_MODE:
      portENTER_CRITICAL(&g_foc_mux);
      g_foc_params.mode = cmd.mode;
      portEXIT_CRITICAL(&g_foc_mux);
      DemoCDC.printf("@NFOCUT ACK MODE %s\n", mode_to_str(cmd.mode));
      break;

    case CDC_CMD_HAPTIC:
      portENTER_CRITICAL(&g_foc_mux);
      if (cmd.has_det)  g_foc_params.detent_strength = cmd.det;
      if (cmd.has_fric) g_foc_params.friction_gain   = cmd.fric;
      if (cmd.has_deg)  g_foc_params.step_deg        = cmd.deg;
      if (cmd.has_min)  g_foc_params.min_pos         = cmd.min_pos;
      if (cmd.has_max)  g_foc_params.max_pos         = cmd.max_pos;
      portEXIT_CRITICAL(&g_foc_mux);
      DemoCDC.println("@NFOCUT ACK HAPTIC");
      break;

    case CDC_CMD_RGB:
      if (cmd.has_zone && cmd.zone == 0u) {
        DemoCDC.println("@NFOCUT ERR RGB status_zone_reserved");
        break;
      }
      g_rgb.bri = cmd.bri;
      if (cmd.has_zone && cmd.zone <= 4u) {
        if (cmd.clear_zone) {
          g_rgb.zone_custom[cmd.zone] = false;
          g_rgb.zone_r[cmd.zone] = 0u;
          g_rgb.zone_g[cmd.zone] = 0u;
          g_rgb.zone_b[cmd.zone] = 0u;
          if (cmd.zone == 4u) {
            for (int k = 0; k < LK_COUNT; k++) {
              g_rgb.key_custom[k] = false;
              g_rgb.key_r[k] = 0u;
              g_rgb.key_g[k] = 0u;
              g_rgb.key_b[k] = 0u;
            }
          }
        } else {
          g_rgb.zone_custom[cmd.zone] = true;
          g_rgb.zone_r[cmd.zone] = cmd.r;
          g_rgb.zone_g[cmd.zone] = cmd.g;
          g_rgb.zone_b[cmd.zone] = cmd.b;
        }
      } else if (cmd.has_key && cmd.rgb_key < (uint8_t)LK_COUNT) {
        g_rgb.key_custom[cmd.rgb_key] = true;
        g_rgb.key_r[cmd.rgb_key] = cmd.r;
        g_rgb.key_g[cmd.rgb_key] = cmd.g;
        g_rgb.key_b[cmd.rgb_key] = cmd.b;
      }
      DemoCDC.println("@NFOCUT ACK RGB");
      break;

    case CDC_CMD_RGBGET: {
      char z1[16], z2[16], z3[16];
      format_zone_color(z1, sizeof(z1), 1u);
      format_zone_color(z2, sizeof(z2), 2u);
      format_zone_color(z3, sizeof(z3), 3u);
      DemoCDC.printf("@NFOCUT RGBSTATE bri=%u z1=%s z2=%s z3=%s z4=#%02x%02x%02x\n",
                     (unsigned)g_rgb.bri, z1, z2, z3,
                     g_rgb.zone_r[4], g_rgb.zone_g[4], g_rgb.zone_b[4]);
      for (int k = 0; k < LK_COUNT; k++) {
        if (g_rgb.key_custom[k]) {
          DemoCDC.printf("@NFOCUT RGBKEY key=%u color=#%02x%02x%02x\n",
                         (unsigned)k, g_rgb.key_r[k], g_rgb.key_g[k], g_rgb.key_b[k]);
        }
      }
      break;
    }

    case CDC_CMD_KEYMAP: {
      hid_action_t act;
      memset(&act, 0, sizeof(act));
      if (cmd.act_type == 0u) {
        act.type      = (uint8_t)HID_ACT_KEY_CHORD;
        act.modifiers = cmd.mod;
        act.code      = cmd.code;
      } else if (cmd.act_type == 1u) {
        act.type      = (uint8_t)HID_ACT_MOUSE_WHEEL;
        act.modifiers = cmd.mod;
        act.wheel     = (int8_t)(cmd.code & 0xFFu);
        act.pan       = (int8_t)((cmd.code >> 8) & 0xFFu);
      } else {
        act.type      = (uint8_t)HID_ACT_CONSUMER;
        act.code      = cmd.code;
      }
      keymap_set_custom_key(&g_keymap, g_keymap.profile, cmd.key, act);
      DemoCDC.printf("@NFOCUT ACK KEYMAP %u\n", (unsigned)cmd.key);
      break;
    }

    case CDC_CMD_TELEM:
      g_telem_level = cmd.telem;
      DemoCDC.printf("@NFOCUT ACK TELEM %u\n", (unsigned)g_telem_level);
      break;

    case CDC_CMD_HID:
      g_hid_enabled = cmd.hid_en;
      if (!g_hid_enabled) {
        send_empty_key_report();
      } else {
        // 重新开启 HID 时立即同步当前长按状态，避免主机按键态错位
        send_base_key_report();
      }
      DemoCDC.printf("@NFOCUT ACK HID %u\n", (unsigned)g_hid_enabled);
      break;

    case CDC_CMD_DIAG:
      DemoCDC.printf("@NFOCUT DIAG foc=%u mode=%s ang=%.2f vel=%.2f pos=%ld\n",
                     snap.ready ? 1u : 0u, mode_to_str(params.mode),
                     snap.angle_rad * 57.2957795f, snap.velocity_rad_s,
                     (long)snap.detent_pos);
      break;

    case CDC_CMD_REINIT:
      portENTER_CRITICAL(&g_foc_mux);
      g_foc_params.reinit_request = true;
      portEXIT_CRITICAL(&g_foc_mux);
      DemoCDC.printf("@NFOCUT ACK REINIT foc=%u\n", snap.ready ? 1u : 0u);
      break;

    case CDC_CMD_SAVE:
      // 最小 Demo 仅返回 ACK；实际产品可在此接入 ESP32 Preferences/NVS 持久化
      DemoCDC.println("@NFOCUT ACK SAVE");
      break;

    case CDC_CMD_RESET:
      keymap_init(&g_keymap);
      rgb_state_reset();
      g_telem_level = 0u;
      g_hid_enabled = 1u;
      g_held_mask   = 0u;
      send_empty_key_report();
      portENTER_CRITICAL(&g_foc_mux);
      g_foc_params.mode            = (uint8_t)FLYWHEEL_JOG;
      g_foc_params.detent_strength = 1.2f;
      g_foc_params.friction_gain   = 0.08f;
      g_foc_params.step_deg        = 15.0f;
      g_foc_params.min_pos         = 0;
      g_foc_params.max_pos         = -1;
      portEXIT_CRITICAL(&g_foc_mux);
      DemoCDC.println("@NFOCUT ACK RESET");
      break;

    default:
      break;
  }
}

static void poll_cdc_rx(void) {
  size_t processed = 0u;
  while (DemoCDC.available() > 0 && processed < kMaxCdcBytesPerLoop) {
    const uint8_t b = (uint8_t)DemoCDC.read();
    processed++;
    cdc_cmd_t cmd;
    const char *stage = nullptr;
    const char *reason = nullptr;
    const cdc_feed_result_t r = cdc_parser_feed(&g_cdc_parser, b, &cmd, &stage, &reason);
    if (r == CDC_FEED_CMD) {
      handle_cdc_cmd(cmd);
    } else if (r == CDC_FEED_ERR) {
      DemoCDC.printf("@NFOCUT ERR %s %s\n", stage ? stage : "UNKNOWN", reason ? reason : "error");
    }
  }
}

void setup(void) {
  input_bus_init(&g_input);
  keymap_init(&g_keymap);
  cdc_parser_init(&g_cdc_parser);
  rgb_state_reset();

  pinMode(DEMO_PIN_EC1_A, INPUT_PULLUP);
  pinMode(DEMO_PIN_EC1_B, INPUT_PULLUP);
  pinMode(DEMO_PIN_EC1_SW, INPUT_PULLUP);
  pinMode(DEMO_PIN_EC2_A, INPUT_PULLUP);
  pinMode(DEMO_PIN_EC2_B, INPUT_PULLUP);
  pinMode(DEMO_PIN_EC2_SW, INPUT_PULLUP);

  ec11_init(&g_ec1, (uint8_t)digitalRead(DEMO_PIN_EC1_A),
            (uint8_t)digitalRead(DEMO_PIN_EC1_B),
            (uint8_t)(digitalRead(DEMO_PIN_EC1_SW) == LOW));
  ec11_init(&g_ec2, (uint8_t)digitalRead(DEMO_PIN_EC2_A),
            (uint8_t)digitalRead(DEMO_PIN_EC2_B),
            (uint8_t)(digitalRead(DEMO_PIN_EC2_SW) == LOW));

#if DEMO_ENABLE_MATRIX
  matrix_hw_init();
#endif

  // 初始化标准 USB 复合设备（Keyboard + Mouse + Consumer + CDC）
  // 注：Arduino-ESP32 的 tud_descriptor_string_cb 按单字节 ASCII 转 UTF-16LE，
  // 不可传入多字节 UTF-8 上标字符，故此处使用纯 ASCII 名称对应品牌 Nᵏ FOCut。
  USB.productName("Nk FOCut Demo");
  USB.manufacturerName("Nk FOCut");
  DemoCDC.begin(115200);
  DemoKeyboard.begin();
  DemoMouse.begin();
  DemoConsumer.begin();
  USB.begin();

#if DEMO_ENABLE_FOC
  xTaskCreatePinnedToCore(foc_task_loop, "foc_demo", 4096, nullptr, 5, nullptr, 0);
#endif
}

void loop(void) {
  const uint32_t now_ms = millis();

  // 1. 处理上位机 @NFOCUT CDC 指令（限流保护）
  poll_cdc_rx();

  // 2. 扫描机械键区并合流输出标准 6KRO HID（记录步进前双源位图以精确标记 MAT/UART）
  const uint16_t prev_mat_mask  = g_input.matrix_stable_mask;
  const uint16_t prev_uart_mask = g_input.uart_mask;
#if DEMO_ENABLE_MATRIX
  input_bus_feed_matrix_raw(&g_input, matrix_hw_scan(), now_ms);
#endif
  uint8_t pressed[LK_COUNT];
  uint8_t released[LK_COUNT];
  int np = 0, nr = 0;
  input_bus_step(&g_input, now_ms, pressed, &np, released, &nr);

  bool keys_dirty = false;
  for (int i = 0; i < nr; i++) {
    const uint8_t id = released[i];
    const uint16_t bit = (uint16_t)(1u << id);
    if (g_held_mask & bit) {
      g_held_mask &= (uint16_t)~bit;
      keys_dirty = true;
    }
    if (g_telem_level >= 1u) {
      const char *src = ((prev_uart_mask & bit) && !(prev_mat_mask & bit)) ? "UART" : "MAT";
      DemoCDC.printf("@NFOCUT EVT KEY id=%u state=0 src=%s\n", (unsigned)id, src);
    }
  }
  for (int i = 0; i < np; i++) {
    const uint8_t id = pressed[i];
    const uint16_t bit = (uint16_t)(1u << id);
    const hid_action_t act = keymap_get_key_action(&g_keymap, id);
    if (act.type == (uint8_t)HID_ACT_KEY_CHORD) {
      g_held_actions[id] = act;
      g_held_mask |= bit;
      keys_dirty = true;
    } else {
      emit_tap_action(act);
    }
    if (g_telem_level >= 1u) {
      const char *src = ((g_input.uart_mask & bit) && !(g_input.matrix_stable_mask & bit)) ? "UART" : "MAT";
      DemoCDC.printf("@NFOCUT EVT KEY id=%u state=1 src=%s\n", (unsigned)id, src);
    }
  }
  if (keys_dirty) {
    send_base_key_report();
  }

  // 3. 轮询两颗 EC11 编码器
  int8_t d1 = 0, sw1 = 0, d2 = 0, sw2 = 0;
  ec11_step(&g_ec1, (uint8_t)digitalRead(DEMO_PIN_EC1_A),
            (uint8_t)digitalRead(DEMO_PIN_EC1_B),
            (uint8_t)(digitalRead(DEMO_PIN_EC1_SW) == LOW),
            now_ms, &d1, &sw1);
  if (d1 != 0) {
    g_ec1_pos += d1;
    emit_tap_action(keymap_ec11_turn_action(0u, d1));
    if (g_telem_level >= 1u) {
      DemoCDC.printf("@NFOCUT EVT ENC id=1 delta=%d pos=%ld\n", (int)d1, (long)g_ec1_pos);
    }
  }
  if (sw1 > 0) {
    emit_tap_action(keymap_ec11_click_action(0u));
    if (g_telem_level >= 1u) {
      DemoCDC.println("@NFOCUT EVT ENC id=1 click=1");
    }
  }

  ec11_step(&g_ec2, (uint8_t)digitalRead(DEMO_PIN_EC2_A),
            (uint8_t)digitalRead(DEMO_PIN_EC2_B),
            (uint8_t)(digitalRead(DEMO_PIN_EC2_SW) == LOW),
            now_ms, &d2, &sw2);
  if (d2 != 0) {
    g_ec2_pos += d2;
    emit_tap_action(keymap_ec11_turn_action(1u, d2));
    if (g_telem_level >= 1u) {
      DemoCDC.printf("@NFOCUT EVT ENC id=2 delta=%d pos=%ld\n", (int)d2, (long)g_ec2_pos);
    }
  }
  if (sw2 > 0) {
    emit_tap_action(keymap_ec11_click_action(1u));
    if (g_telem_level >= 1u) {
      DemoCDC.println("@NFOCUT EVT ENC id=2 click=1");
    }
  }

  // 4. 读取 Core 0 飞轮快照，上报 id=0 编码器事件并映射为标准 HID 动作
  FocSnapshot snap;
  FocSharedParams params;
  static uint32_t last_foc_epoch  = 0u;
  static bool     foc_epoch_valid = false;
  portENTER_CRITICAL(&g_foc_mux);
  snap   = g_foc_snap;
  params = g_foc_params;
  portEXIT_CRITICAL(&g_foc_mux);

  if (snap.ready) {
    if (!g_fw_pos_valid || !foc_epoch_valid || snap.epoch != last_foc_epoch) {
      // 重锚点（模式切换 / REINIT / HAPTIC deg、min、max 变化）后只同步基准，不产生幻影事件
      g_fw_pos_valid  = true;
      foc_epoch_valid = true;
      last_foc_epoch  = snap.epoch;
      g_fw_last_pos   = snap.detent_pos;
      keymap_flywheel_resync(&g_keymap, snap.detent_pos, snap.angle_rad);
    } else if (snap.detent_pos != g_fw_last_pos) {
      const int32_t fw_delta = snap.detent_pos - g_fw_last_pos;
      g_fw_last_pos = snap.detent_pos;
      if (g_telem_level >= 1u) {
        DemoCDC.printf("@NFOCUT EVT ENC id=0 delta=%ld pos=%ld\n",
                       (long)fw_delta, (long)snap.detent_pos);
      }
    }

    hid_action_t taps[8];
    const float step_rad = (params.step_deg > 0.5f ? params.step_deg : 15.0f) * 0.0174532925f;
    const int n_taps = keymap_flywheel_step(&g_keymap, (flywheel_mode_t)params.mode,
                                            snap.detent_pos, snap.angle_rad,
                                            snap.spring_anchor, step_rad,
                                            now_ms, taps, 8);
    for (int i = 0; i < n_taps; i++) {
      emit_tap_action(taps[i]);
    }
  } else {
    g_fw_pos_valid = false;
  }

  // 5. TELEM=2 时以约 100 Hz 输出高速运动采样
  static uint32_t last_smp_ms = 0u;
  if (g_telem_level >= 2u && (now_ms - last_smp_ms >= 10u) && DemoCDC.availableForWrite() >= 64) {
    last_smp_ms = now_ms;
    DemoCDC.printf("@NFOCUT SMP t=%lu pos=%ld ang=%.2f vel=%.3f tq=%.3f\n",
                   (unsigned long)now_ms, (long)snap.detent_pos,
                   snap.angle_rad * 57.2957795f, snap.velocity_rad_s,
                   snap.torque_cmd);
  }

  delay(1);
}
