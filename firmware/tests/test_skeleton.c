// Nᵏ FOCut 最小结合层纯 C99 宿主机单元测试（免硬件全路径验证 ec11 / input_bus / keymap_hid / cdc_proto）

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cdc_proto.h"
#include "ec11.h"
#include "input_bus.h"
#include "keymap_hid.h"

static int g_pass = 0;
static int g_fail = 0;

#define EXPECT_TRUE(cond)                                                      \
  do {                                                                         \
    if (cond) {                                                                \
      g_pass++;                                                                \
    } else {                                                                   \
      g_fail++;                                                                \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
    }                                                                          \
  } while (0)

static cdc_feed_result_t feed_line(cdc_parser_t *p, const char *s, cdc_cmd_t *cmd,
                                   const char **stage, const char **reason) {
  cdc_feed_result_t r = CDC_FEED_NONE;
  for (size_t i = 0; s[i] != '\0'; i++) {
    r = cdc_parser_feed(p, (uint8_t)s[i], cmd, stage, reason);
  }
  return r;
}

static void test_ec11(void) {
  ec11_t e;
  ec11_init(&e, 1, 1, 0);

  // 顺时针完整 4 步：11 -> 01 -> 00 -> 10 -> 11 => delta = +1
  const uint8_t cw[4][2] = {{0, 1}, {0, 0}, {1, 0}, {1, 1}};
  int8_t d = 0, sw = 0;
  for (int i = 0; i < 4; i++) {
    ec11_step(&e, cw[i][0], cw[i][1], 0, (uint32_t)(i + 1), &d, &sw);
    if (i < 3) EXPECT_TRUE(d == 0);
    else       EXPECT_TRUE(d == 1);
    EXPECT_TRUE(sw == 0);
  }

  // 逆时针完整 4 步：11 -> 10 -> 00 -> 01 -> 11 => delta = -1
  const uint8_t ccw[4][2] = {{1, 0}, {0, 0}, {0, 1}, {1, 1}};
  for (int i = 0; i < 4; i++) {
    ec11_step(&e, ccw[i][0], ccw[i][1], 0, (uint32_t)(10 + i), &d, &sw);
    if (i < 3) EXPECT_TRUE(d == 0);
    else       EXPECT_TRUE(d == -1);
  }

  // 双 bit 同步跳变噪声应被忽略
  ec11_step(&e, 0, 0, 0, 20, &d, &sw);
  EXPECT_TRUE(d == 0);

  // 按键消抖（>= 10 ms 才触发按下/抬起沿）
  ec11_step(&e, 1, 1, 1, 100, &d, &sw);
  EXPECT_TRUE(sw == 0);
  ec11_step(&e, 1, 1, 1, 109, &d, &sw);
  EXPECT_TRUE(sw == 0);
  ec11_step(&e, 1, 1, 1, 110, &d, &sw);
  EXPECT_TRUE(sw == 1);
  ec11_step(&e, 1, 1, 0, 120, &d, &sw);
  EXPECT_TRUE(sw == 0);
  ec11_step(&e, 1, 1, 0, 130, &d, &sw);
  EXPECT_TRUE(sw == -1);
}

static void test_input_bus(void) {
  input_bus_t bus;
  input_bus_init(&bus);

  uint8_t pressed[LK_COUNT], released[LK_COUNT];
  int np = 0, nr = 0;

  // 本地矩阵 5ms 消抖：R0C0 = LK_7 (bit 0)
  input_bus_feed_matrix_raw(&bus, 0x0001u, 10);
  input_bus_step(&bus, 10, pressed, &np, released, &nr);
  EXPECT_TRUE(np == 0 && nr == 0);

  input_bus_feed_matrix_raw(&bus, 0x0001u, 15);
  input_bus_step(&bus, 15, pressed, &np, released, &nr);
  EXPECT_TRUE(np == 1 && pressed[0] == LK_7 && nr == 0);
  EXPECT_TRUE((bus.matrix_stable_mask & (1u << LK_7)) != 0u);
  EXPECT_TRUE((bus.uart_mask & (1u << LK_7)) == 0u);

  // 外部串口 20-bit 位图映射校验：bit16=LK_0, bit17=LK_DOT, bit18=LK_ENTER, bit15=空位
  const uint32_t ext_bits = (1u << 15) | (1u << 16) | (1u << 17) | (1u << 18);
  input_bus_feed_ext_bitmap(&bus, ext_bits, 20);
  input_bus_step(&bus, 20, pressed, &np, released, &nr);
  EXPECT_TRUE(np == 3 && nr == 0);
  EXPECT_TRUE((bus.uart_mask & (1u << LK_0)) != 0u && (bus.matrix_stable_mask & (1u << LK_0)) == 0u);
  EXPECT_TRUE((input_bus_merged_mask(&bus) & (1u << LK_DOT)) != 0u);
  EXPECT_TRUE((input_bus_merged_mask(&bus) & (1u << LK_ENTER)) != 0u);
  EXPECT_TRUE(input_bus_uart_online(&bus) == 1u);

  // 2500ms 发心跳续命：3021ms 时仍在线，不提前超时释放
  input_bus_feed_ext_heartbeat(&bus, 2500);
  input_bus_step(&bus, 3021, pressed, &np, released, &nr);
  EXPECT_TRUE(input_bus_uart_online(&bus) == 1u && nr == 0);

  // 心跳后超 3000ms（5501ms）：自动超时清零 UART 源，但保留本地矩阵 LK_7
  input_bus_step(&bus, 5501, pressed, &np, released, &nr);
  EXPECT_TRUE(input_bus_uart_online(&bus) == 0u);
  EXPECT_TRUE(nr == 3 && np == 0);
  EXPECT_TRUE(input_bus_merged_mask(&bus) == (1u << LK_7));
}

static void test_keymap_hid(void) {
  keymap_state_t km;
  keymap_init(&km);

  // 预设切换与自定义键覆盖
  EXPECT_TRUE(keymap_get_key_action(&km, LK_0).code == 0x2Cu); // Space
  EXPECT_TRUE(keymap_set_profile(&km, PROFILE_RESOLVE) == 1);
  EXPECT_TRUE(keymap_get_key_action(&km, LK_ENTER).modifiers == HID_MOD_LSHIFT);
  EXPECT_TRUE(keymap_get_key_action(&km, LK_ENTER).code == 0x2Au);
  EXPECT_TRUE(keymap_set_profile(&km, 99u) == 0);

  // EC11 默认标准 HID 动作
  const hid_action_t ec1_turn = keymap_ec11_turn_action(0, 1);
  EXPECT_TRUE(ec1_turn.type == HID_ACT_MOUSE_WHEEL && ec1_turn.modifiers == HID_MOD_LALT && ec1_turn.wheel == 1);
  const hid_action_t ec1_click = keymap_ec11_click_action(0);
  EXPECT_TRUE(ec1_click.type == HID_ACT_KEY_CHORD && ec1_click.modifiers == HID_MOD_LSHIFT && ec1_click.code == 0x1Du);
  const hid_action_t ec2_click = keymap_ec11_click_action(1);
  EXPECT_TRUE(ec2_click.type == HID_ACT_KEY_CHORD && ec2_click.code == 0x28u);

  // 1) 飞轮 JOG：首次同步基准不发键，之后增量发 Right / Left
  hid_action_t taps[8];
  int n = keymap_flywheel_step(&km, FLYWHEEL_JOG, 10, 0.0f, 0.0f, 0.25f, 1, taps, 8);
  EXPECT_TRUE(n == 0);
  n = keymap_flywheel_step(&km, FLYWHEEL_JOG, 12, 0.5f, 0.0f, 0.25f, 2, taps, 8);
  EXPECT_TRUE(n == 2 && taps[0].code == 0x4Fu && taps[1].code == 0x4Fu);
  n = keymap_flywheel_step(&km, FLYWHEEL_JOG, 11, 0.25f, 0.0f, 0.25f, 3, taps, 8);
  EXPECT_TRUE(n == 1 && taps[0].code == 0x50u);

  // 2) 飞轮 SHTL：超 ±8° 发 L/J，回 ±6° 内发 K，NaN 静默忽略
  n = keymap_flywheel_step(&km, FLYWHEEL_SHTL, 0, 0.0f, 0.0f, 0.25f, 4, taps, 8);
  EXPECT_TRUE(n == 0);
  n = keymap_flywheel_step(&km, FLYWHEEL_SHTL, 0, NAN, 0.0f, 0.25f, 5, taps, 8);
  EXPECT_TRUE(n == 0);
  n = keymap_flywheel_step(&km, FLYWHEEL_SHTL, 0, 0.20f, 0.0f, 0.25f, 6, taps, 8);
  EXPECT_TRUE(n == 1 && taps[0].code == 0x0Fu); // L
  n = keymap_flywheel_step(&km, FLYWHEEL_SHTL, 0, -0.20f, 0.0f, 0.25f, 7, taps, 8);
  EXPECT_TRUE(n == 1 && taps[0].code == 0x0Du); // J（快速反向跨区）
  n = keymap_flywheel_step(&km, FLYWHEEL_SHTL, 0, 0.02f, 0.0f, 0.25f, 8, taps, 8);
  EXPECT_TRUE(n == 1 && taps[0].code == 0x0Eu); // K 暂停

  // 3) 飞轮 SCRL：正常水平滚轮、跨越 ±π 回绕保护与防洪泛限幅
  const float step = 0.20f;
  n = keymap_flywheel_step(&km, FLYWHEEL_SCRL, 0, 3.05f, 0.0f, step, 10, taps, 8);
  EXPECT_TRUE(n == 0); // 首次切模式同步基准
  // 跨过 +π -> -π：实际正向前进 ≈ +0.233 rad（1 格），绝不应误判为倒转 -6.05 rad
  n = keymap_flywheel_step(&km, FLYWHEEL_SCRL, 0, -3.00f, 0.0f, step, 11, taps, 8);
  EXPECT_TRUE(n == 1 && taps[0].type == HID_ACT_MOUSE_WHEEL && taps[0].pan == 1 && taps[0].wheel == 0);
  // 跨过 -π -> +π：实际反向后退 ≈ -0.233 rad（-1 格）
  n = keymap_flywheel_step(&km, FLYWHEEL_SCRL, 0, 3.05f, 0.0f, step, 12, taps, 8);
  EXPECT_TRUE(n == 1 && taps[0].type == HID_ACT_MOUSE_WHEEL && taps[0].pan == -1);
  // 超大幅度突变受 max_actions 与 accum<=4 限幅保护
  n = keymap_flywheel_step(&km, FLYWHEEL_SCRL, 0, 1.05f, 0.0f, step, 13, taps, 2);
  EXPECT_TRUE(n == 2 && taps[0].pan == -1 && taps[1].pan == -1);

  // 4) 重锚点同步：同模式内 detent_pos 突跳前先 resync，不产生幻影键，之后正常步进恢复
  n = keymap_flywheel_step(&km, FLYWHEEL_JOG, 20, 0.0f, 0.0f, 0.25f, 14, taps, 8);
  EXPECT_TRUE(n == 0); // 切回 JOG，同步基准
  keymap_flywheel_resync(&km, 50, 1.2f); // 模拟 HAPTIC deg / REINIT 重锚
  n = keymap_flywheel_step(&km, FLYWHEEL_JOG, 50, 1.2f, 0.0f, 0.25f, 15, taps, 8);
  EXPECT_TRUE(n == 0);
  n = keymap_flywheel_step(&km, FLYWHEEL_JOG, 51, 1.2f, 0.0f, 0.25f, 16, taps, 8);
  EXPECT_TRUE(n == 1 && taps[0].code == 0x4Fu);
}

static void test_cdc_proto(void) {
  cdc_parser_t p;
  cdc_parser_init(&p);

  cdc_cmd_t cmd;
  const char *stage = NULL, *reason = NULL;

  // 普通日志行静默忽略
  EXPECT_TRUE(feed_line(&p, "[boot] ready\n", &cmd, &stage, &reason) == CDC_FEED_NONE);

  // 基础单字/单参命令：PING / MODE / PROFILE / TELEM / HID / DIAG / REINIT / SAVE / RESET / RGBGET
  EXPECT_TRUE(feed_line(&p, "@NFOCUT PING\r\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_PING);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT PROFILE 1\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_PROFILE && cmd.profile == 1u);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT MODE SHTL\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_MODE && cmd.mode == 1u);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT TELEM 2\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_TELEM && cmd.telem == 2u);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT TELEM 3\n", &cmd, &stage, &reason) == CDC_FEED_ERR);
  EXPECT_TRUE(strcmp(stage, "TELEM") == 0);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT HID 0\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_HID && cmd.hid_en == 0u);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT HAPTIC det=1.5 fric=0.1 deg=12.0 min=-10 max=10\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_HAPTIC && cmd.has_det && fabsf(cmd.det - 1.5f) < 1e-4f);
  EXPECT_TRUE(cmd.has_min && cmd.min_pos == -10 && cmd.has_max && cmd.max_pos == 10);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT DIAG\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_DIAG);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT REINIT\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_REINIT);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT SAVE\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_SAVE);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT RESET\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_RESET);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT RGBGET\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_RGBGET);

  // RGB 全部合法路径：仅 bri、zone 设色、zone auto=1、单键 key=0..12
  EXPECT_TRUE(feed_line(&p, "@NFOCUT RGB bri=50\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_RGB && cmd.bri == 50u && !cmd.has_zone && !cmd.has_key);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT RGB bri=60 zone=1 r=0 g=180 b=255\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_RGB && cmd.bri == 60u && cmd.has_zone && cmd.zone == 1u && cmd.b == 255u);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT RGB bri=60 zone=2 auto=1\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_RGB && cmd.has_zone && cmd.zone == 2u && cmd.clear_zone == 1u);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT RGB bri=45 key=12 r=255 g=64 b=0\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_RGB && cmd.has_key && cmd.rgb_key == 12u && cmd.r == 255u && cmd.g == 64u);

  // RGB 错误路径：超亮度上限、缺 bri、zone 与 key 冲突、auto 带 rgb、key 越界
  EXPECT_TRUE(feed_line(&p, "@NFOCUT RGB bri=120\n", &cmd, &stage, &reason) == CDC_FEED_ERR);
  EXPECT_TRUE(strcmp(stage, "RGB") == 0);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT RGB zone=1 r=1 g=2 b=3\n", &cmd, &stage, &reason) == CDC_FEED_ERR);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT RGB bri=40 zone=1 key=1 r=1 g=2 b=3\n", &cmd, &stage, &reason) == CDC_FEED_ERR);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT RGB bri=40 zone=1 auto=1 r=1 g=2 b=3\n", &cmd, &stage, &reason) == CDC_FEED_ERR);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT RGB bri=40 key=13 r=1 g=2 b=3\n", &cmd, &stage, &reason) == CDC_FEED_ERR);

  // KEYMAP 全部类型（KEY / WHEEL / MEDIA）与错误路径
  EXPECT_TRUE(feed_line(&p, "@NFOCUT KEYMAP key=11 type=KEY mod=00 code=2C\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_KEYMAP && cmd.key == 11u && cmd.act_type == 0u && cmd.code == 0x2Cu);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT KEYMAP key=3 type=WHEEL mod=04 code=0001\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_KEYMAP && cmd.act_type == 1u && cmd.mod == 0x04u && cmd.code == 0x0001u);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT KEYMAP key=0 type=MEDIA mod=00 code=00CD\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_KEYMAP && cmd.act_type == 2u && cmd.code == 0x00CDu);

  EXPECT_TRUE(feed_line(&p, "@NFOCUT KEYMAP key=13 type=KEY mod=00 code=2C\n", &cmd, &stage, &reason) == CDC_FEED_ERR);
  EXPECT_TRUE(strcmp(stage, "KEYMAP") == 0);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT KEYMAP key=0 type=BAD mod=00 code=2C\n", &cmd, &stage, &reason) == CDC_FEED_ERR);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT KEYMAP key=0 type=KEY mod=ZZ code=2C\n", &cmd, &stage, &reason) == CDC_FEED_ERR);
  EXPECT_TRUE(feed_line(&p, "@NFOCUT KEYMAP key=0 type=KEY mod=00\n", &cmd, &stage, &reason) == CDC_FEED_ERR);

  // 未知命令与 >128 字节 OVERFLOW 防护
  EXPECT_TRUE(feed_line(&p, "@NFOCUT INFO\n", &cmd, &stage, &reason) == CDC_FEED_ERR);
  EXPECT_TRUE(strcmp(stage, "UNKNOWN") == 0);

  char long_line[150];
  memset(long_line, 'A', 140);
  long_line[140] = '\n';
  long_line[141] = '\0';
  EXPECT_TRUE(feed_line(&p, long_line, &cmd, &stage, &reason) == CDC_FEED_ERR);
  EXPECT_TRUE(strcmp(stage, "OVERFLOW") == 0 && strcmp(reason, "line_too_long") == 0);

  // 溢出后解析器自动复位，下一行正常解析
  EXPECT_TRUE(feed_line(&p, "@NFOCUT PING\n", &cmd, &stage, &reason) == CDC_FEED_CMD);
  EXPECT_TRUE(cmd.type == CDC_CMD_PING);
}

int main(void) {
  test_ec11();
  test_input_bus();
  test_keymap_hid();
  test_cdc_proto();

  printf("Nᵏ FOCut skeleton unit tests: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
