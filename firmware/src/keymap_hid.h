// 双预设键位表 + 飞轮三模式标准 HID 动作生成（纯 C99，可宿主机单测）
//
// 口径：docs/上位机CDC控制协议.md §2（默认预设）与 §3（EC11/飞轮动作）
// 使用标准 USB HID Keyboard/Keypad Page (0x07) Usage ID 与 Boot Modifier 掩码。

#ifndef KEYMAP_HID_H
#define KEYMAP_HID_H

#include <stdint.h>

#include "input_bus.h"  // LK_COUNT / logical_key_id_t

#ifdef __cplusplus
extern "C" {
#endif

#define HID_MOD_NONE   0x00u
#define HID_MOD_LCTRL  0x01u
#define HID_MOD_LSHIFT 0x02u
#define HID_MOD_LALT   0x04u  // macOS Option
#define HID_MOD_LGUI   0x08u  // macOS Cmd

typedef enum {
  PROFILE_JIANYING = 0,
  PROFILE_RESOLVE  = 1,
  PROFILE_COUNT    = 2
} profile_id_t;

typedef enum {
  FLYWHEEL_JOG  = 0, // 对应 HAPTIC_MODE_DETENT
  FLYWHEEL_SHTL = 1, // 对应 HAPTIC_MODE_SPRING
  FLYWHEEL_SCRL = 2, // 对应 HAPTIC_MODE_FRICTION
  FLYWHEEL_MODE_COUNT = 3
} flywheel_mode_t;

typedef enum {
  HID_ACT_NONE = 0,
  HID_ACT_KEY_CHORD,   // mod + keycode (Usage ID 0x07 page)
  HID_ACT_MOUSE_WHEEL, // mod + wheel(垂直) + pan(水平)
  HID_ACT_CONSUMER     // 16-bit consumer usage
} hid_act_type_t;

typedef struct {
  uint8_t  type;      // hid_act_type_t
  uint8_t  modifiers; // HID_MOD_* 位掩码
  uint16_t code;      // KEY_CHORD: 0x07 Usage ID; CONSUMER: 16-bit code
  int8_t   wheel;     // 垂直滚轮步进
  int8_t   pan;       // 水平滚轮步进
} hid_action_t;

typedef struct {
  uint8_t profile;       // profile_id_t
  uint8_t flywheel_mode; // flywheel_mode_t
  hid_action_t keys[PROFILE_COUNT][LK_COUNT];

  // 飞轮三模式追踪器内部基准（调用方只通过 API 访问）
  uint8_t  tracker_valid;
  uint8_t  tracker_mode;
  int32_t  jog_last_pos;
  int8_t   shtl_gear;     // -1 = J 反转档，0 = 死区，+1 = L 正转档
  float    scrl_accum;    // 虚拟步进累积（单位：格）
  float    scrl_last_angle;
} keymap_state_t;

void keymap_init(keymap_state_t *km);

int keymap_set_profile(keymap_state_t *km, uint8_t profile_id);
int keymap_set_custom_key(keymap_state_t *km, uint8_t profile_id, uint8_t key_id,
                          hid_action_t act);
hid_action_t keymap_get_key_action(const keymap_state_t *km, uint8_t key_id);

hid_action_t keymap_ec11_turn_action(uint8_t ec_index, int8_t delta);
hid_action_t keymap_ec11_click_action(uint8_t ec_index);

// 飞轮三模式追踪器。模式切换/首次调用只同步基准，不发键。
// 角度契约：shaft_angle 与 spring_anchor 须为连续多圈累计机械角（单位 rad，如 SimpleFOC shaft_angle）；
//   - JOG 仅消费整数 detent_pos 增量，无 2π 边界问题；
//   - SHTL 依赖 shaft_angle - spring_anchor 的连续偏转角（不可擅自折返 ±π，以免超半圈误反转）；
//   - SCRL 额外兼容单圈 [-π, π] / [0, 2π) 传感器回绕保护。
// 返回写入 out_tap_actions 的动作个数，最多 max_actions 个。
int keymap_flywheel_step(keymap_state_t *km, flywheel_mode_t mode, int32_t detent_pos,
                         float shaft_angle, float spring_anchor,
                         float step_width_rad, uint32_t now_ms,
                         hid_action_t *out_tap_actions, int max_actions);

// 重锚点同步：模式切换、REINIT 或 HAPTIC deg/min/max 变化会让 detent_pos 基准突跳，
// 调用方在消费快照前调用本函数同步追踪器基准，避免幻影键与幻影遥测。只同步基准，绝不发键。
void keymap_flywheel_resync(keymap_state_t *km, int32_t detent_pos, float shaft_angle);

#ifdef __cplusplus
}
#endif

#endif // KEYMAP_HID_H
