// 双预设键位表与飞轮三模式动作生成实现，见 keymap_hid.h

#include "keymap_hid.h"

#include <math.h>

#define CHORD_INIT(mod, code) { HID_ACT_KEY_CHORD, (uint8_t)(mod), (uint16_t)(code), 0, 0 }
#define NONE_INIT             { HID_ACT_NONE, 0, 0, 0, 0 }

#define SHTL_DEG 0.0174532925f
#define SHTL_ENTER_RAD (8.0f * SHTL_DEG)  // 进入穿梭档阈值 ±8°
#define SHTL_EXIT_RAD  (6.0f * SHTL_DEG)  // 回中阈值 ±6°（2° 回滞）
#define SCRL_TWO_PI 6.283185307179586f
#define SCRL_PI     3.141592653589793f

// docs/上位机CDC控制协议.md §2：预设 0（PROFILE=0）
static const hid_action_t kProfileJianying[LK_COUNT] = {
  CHORD_INIT(HID_MOD_NONE,              0x14u), // LK_7     Q
  CHORD_INIT(HID_MOD_LGUI,              0x1Du), // LK_8     Cmd+Z
  CHORD_INIT(HID_MOD_NONE,              0x1Au), // LK_9     W
  CHORD_INIT(HID_MOD_LGUI,              0x05u), // LK_PLUS  Cmd+B
  CHORD_INIT(HID_MOD_LGUI,              0x06u), // LK_4     Cmd+C
  CHORD_INIT(HID_MOD_LALT,              0x0Eu), // LK_5     Alt+K
  CHORD_INIT(HID_MOD_LGUI,              0x19u), // LK_6     Cmd+V
  CHORD_INIT(HID_MOD_NONE,              0x10u), // LK_1     M
  CHORD_INIT(HID_MOD_NONE,              0x11u), // LK_2     N
  CHORD_INIT(HID_MOD_LCTRL|HID_MOD_LGUI, 0x09u), // LK_3     Ctrl+Cmd+F
  CHORD_INIT(HID_MOD_NONE,              0x2Au), // LK_ENTER Backspace
  CHORD_INIT(HID_MOD_NONE,              0x2Cu), // LK_0     Space
  CHORD_INIT(HID_MOD_LSHIFT|HID_MOD_LGUI,0x1Du), // LK_DOT   Shift+Cmd+Z
};

// docs/上位机CDC控制协议.md §2：预设 1（PROFILE=1，DaVinci Resolve）
static const hid_action_t kProfileResolve[LK_COUNT] = {
  CHORD_INIT(HID_MOD_LSHIFT,            0x2Fu), // LK_7     Shift+[
  CHORD_INIT(HID_MOD_LGUI,              0x1Du), // LK_8     Cmd+Z
  CHORD_INIT(HID_MOD_LSHIFT,            0x30u), // LK_9     Shift+]
  CHORD_INIT(HID_MOD_LGUI,              0x31u), // LK_PLUS  Cmd+Backslash
  CHORD_INIT(HID_MOD_LGUI,              0x06u), // LK_4     Cmd+C
  CHORD_INIT(HID_MOD_LGUI,              0x2Fu), // LK_5     Cmd+[
  CHORD_INIT(HID_MOD_LGUI,              0x19u), // LK_6     Cmd+V
  CHORD_INIT(HID_MOD_NONE,              0x10u), // LK_1     M
  CHORD_INIT(HID_MOD_NONE,              0x11u), // LK_2     N
  CHORD_INIT(HID_MOD_LGUI,              0x09u), // LK_3     Cmd+F
  CHORD_INIT(HID_MOD_LSHIFT,            0x2Au), // LK_ENTER Shift+Backspace
  CHORD_INIT(HID_MOD_NONE,              0x2Cu), // LK_0     Space
  CHORD_INIT(HID_MOD_LSHIFT|HID_MOD_LGUI,0x1Du), // LK_DOT   Shift+Cmd+Z
};

static hid_action_t make_chord(uint8_t mod, uint16_t code) {
  hid_action_t a;
  a.type = (uint8_t)HID_ACT_KEY_CHORD;
  a.modifiers = mod;
  a.code = code;
  a.wheel = 0;
  a.pan = 0;
  return a;
}

static hid_action_t make_wheel(uint8_t mod, int8_t wheel, int8_t pan) {
  hid_action_t a;
  a.type = (uint8_t)HID_ACT_MOUSE_WHEEL;
  a.modifiers = mod;
  a.code = 0;
  a.wheel = wheel;
  a.pan = pan;
  return a;
}

static hid_action_t make_none(void) {
  hid_action_t a = NONE_INIT;
  return a;
}

void keymap_init(keymap_state_t *km) {
  if (km == 0) return;
  km->profile = (uint8_t)PROFILE_JIANYING;
  km->flywheel_mode = (uint8_t)FLYWHEEL_JOG;
  for (int i = 0; i < LK_COUNT; i++) {
    km->keys[PROFILE_JIANYING][i] = kProfileJianying[i];
    km->keys[PROFILE_RESOLVE][i]  = kProfileResolve[i];
  }
  km->tracker_valid = 0;
  km->tracker_mode = (uint8_t)FLYWHEEL_MODE_COUNT; // 强制首次 step 只同步基准
  km->jog_last_pos = 0;
  km->shtl_gear = 0;
  km->scrl_accum = 0.0f;
  km->scrl_last_angle = 0.0f;
}

int keymap_set_profile(keymap_state_t *km, uint8_t profile_id) {
  if (km == 0 || profile_id >= (uint8_t)PROFILE_COUNT) return 0;
  km->profile = profile_id;
  return 1;
}

int keymap_set_custom_key(keymap_state_t *km, uint8_t profile_id, uint8_t key_id,
                          hid_action_t act) {
  if (km == 0 || profile_id >= (uint8_t)PROFILE_COUNT || key_id >= (uint8_t)LK_COUNT) return 0;
  km->keys[profile_id][key_id] = act;
  return 1;
}

hid_action_t keymap_get_key_action(const keymap_state_t *km, uint8_t key_id) {
  if (km == 0 || key_id >= (uint8_t)LK_COUNT || km->profile >= (uint8_t)PROFILE_COUNT) {
    return make_none();
  }
  return km->keys[km->profile][key_id];
}

hid_action_t keymap_ec11_turn_action(uint8_t ec_index, int8_t delta) {
  if (ec_index > 1u) return make_none();
  // EC11_1 = Option + 垂直滚轮（缩放）；EC11_2 = 垂直滚轮
  return make_wheel(ec_index == 0u ? HID_MOD_LALT : HID_MOD_NONE, delta, 0);
}

hid_action_t keymap_ec11_click_action(uint8_t ec_index) {
  if (ec_index == 0u) return make_chord(HID_MOD_LSHIFT, 0x1Du); // Shift+Z
  if (ec_index == 1u) return make_chord(HID_MOD_NONE,   0x28u); // Enter
  return make_none();
}

void keymap_flywheel_resync(keymap_state_t *km, int32_t detent_pos, float shaft_angle) {
  if (km == 0) return;
  km->tracker_valid   = 1;
  km->jog_last_pos    = detent_pos;
  km->shtl_gear       = 0;
  km->scrl_last_angle = shaft_angle;
}

int keymap_flywheel_step(keymap_state_t *km, flywheel_mode_t mode, int32_t detent_pos,
                         float shaft_angle, float spring_anchor,
                         float step_width_rad, uint32_t now_ms,
                         hid_action_t *out_tap_actions, int max_actions) {
  (void)now_ms; // 三模式基于位置/角度，时间戳预留给后续速度扩展

  if (km == 0 || out_tap_actions == 0 || max_actions <= 0 ||
      (uint8_t)mode >= (uint8_t)FLYWHEEL_MODE_COUNT) {
    return 0;
  }

  // 模式切换与首次调用：只同步基准，绝不产生切换瞬间误发键
  if (!km->tracker_valid || km->tracker_mode != (uint8_t)mode) {
    km->tracker_valid = 1;
    km->tracker_mode = (uint8_t)mode;
    km->flywheel_mode = (uint8_t)mode;
    km->jog_last_pos = detent_pos;
    km->shtl_gear = 0;
    km->scrl_accum = 0.0f;
    km->scrl_last_angle = shaft_angle;
    return 0;
  }

  int n = 0;

  if (mode == FLYWHEEL_JOG) {
    // detent_pos 增量：+1 -> Right(0x4F)，-1 -> Left(0x50)，单步封顶防洪泛
    const int64_t delta = (int64_t)detent_pos - (int64_t)km->jog_last_pos;
    km->jog_last_pos = detent_pos;
    if (delta > 0) {
      const int64_t emit = delta > (int64_t)max_actions ? (int64_t)max_actions : delta;
      for (int64_t i = 0; i < emit; i++) {
        out_tap_actions[n++] = make_chord(HID_MOD_NONE, 0x4Fu);
      }
    } else if (delta < 0) {
      const int64_t emit = (-delta) > (int64_t)max_actions ? (int64_t)max_actions : -delta;
      for (int64_t i = 0; i < emit; i++) {
        out_tap_actions[n++] = make_chord(HID_MOD_NONE, 0x50u);
      }
    }
    return n;
  }

  if (mode == FLYWHEEL_SHTL) {
    if (!isfinite(shaft_angle) || !isfinite(spring_anchor)) {
      return 0;
    }
    const float deflection = shaft_angle - spring_anchor;
    int8_t gear = km->shtl_gear;

    if (gear == 0) {
      if (deflection > SHTL_ENTER_RAD) gear = 1;
      else if (deflection < -SHTL_ENTER_RAD) gear = -1;
    } else if (gear == 1) {
      if (deflection >= -SHTL_EXIT_RAD && deflection <= SHTL_EXIT_RAD) gear = 0;
      else if (deflection < -SHTL_ENTER_RAD) gear = -1; // 快速反向越过死区
    } else { // gear == -1
      if (deflection >= -SHTL_EXIT_RAD && deflection <= SHTL_EXIT_RAD) gear = 0;
      else if (deflection > SHTL_ENTER_RAD) gear = 1;
    }

    if (gear != km->shtl_gear) {
      if (gear == 1)       out_tap_actions[n++] = make_chord(HID_MOD_NONE, 0x0Fu); // L
      else if (gear == -1) out_tap_actions[n++] = make_chord(HID_MOD_NONE, 0x0Du); // J
      else                 out_tap_actions[n++] = make_chord(HID_MOD_NONE, 0x0Eu); // K 暂停
      km->shtl_gear = gear;
    }
    return n;
  }

  // FLYWHEEL_SCRL：FRICTION 下 detent_pos 不动，直接对连续轴角累积虚拟步进
  if (step_width_rad > 0.0f && isfinite(shaft_angle) && isfinite(km->scrl_last_angle)) {
    float d = shaft_angle - km->scrl_last_angle;
    // MT6701 角度在 ±pi 回绕，避免跨圈那一下刷出一堆滚轮
    if (d > SCRL_PI) d -= SCRL_TWO_PI;
    else if (d < -SCRL_PI) d += SCRL_TWO_PI;
    km->scrl_last_angle = shaft_angle;
    km->scrl_accum += d / step_width_rad;

    while (km->scrl_accum >= 1.0f && n < max_actions) {
      out_tap_actions[n++] = make_wheel(HID_MOD_NONE, 0, 1);
      km->scrl_accum -= 1.0f;
    }
    while (km->scrl_accum <= -1.0f && n < max_actions) {
      out_tap_actions[n++] = make_wheel(HID_MOD_NONE, 0, -1);
      km->scrl_accum += 1.0f;
    }
    // 超额步进丢弃，禁止累积值无限增长导致后续持续吐滚轮
    if (km->scrl_accum >  4.0f) km->scrl_accum =  4.0f;
    if (km->scrl_accum < -4.0f) km->scrl_accum = -4.0f;
  } else {
    km->scrl_last_angle = shaft_angle;
  }
  return n;
}
