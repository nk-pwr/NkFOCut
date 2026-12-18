// 双路 EC11 正交状态机解码 + 按键消抖（纯 C99，可宿主机单测）
//
// 方向约定：空闲上拉 (A,B)=(1,1)；顺时针 A 先翻转，格雷序列
//   11 -> 01 -> 00 -> 10 -> 11，完整 4 步 = 1 个卡位，输出 delta = +1。
// 反序输出 -1。单相边沿来回抖动不会凑满 4 步，故不产生假脉冲。

#ifndef EC11_H
#define EC11_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EC11_SW_DEBOUNCE_MS 10u

typedef struct {
  uint8_t  gray_prev;     // 上一次有效 (A<<1|B) 格雷码
  uint8_t  bin_prev;      // 上一次有效二进制相位 0..3
  int8_t   phase;         // 相位累积 -3..3；到 ±4 输出一格并归零
  uint8_t  sw_candidate;  // SW 当前采样候选
  uint8_t  sw_stable;     // SW 消抖后稳定值
  uint32_t sw_since_ms;   // SW 候选首次出现时刻
} ec11_t;

// init_a/init_b: 1=高（空闲），0=低；init_sw_pressed: 1=按下
void ec11_init(ec11_t *e, uint8_t init_a, uint8_t init_b, uint8_t init_sw_pressed);

// 每拍调用；*out_delta = +1/-1/0，*out_sw_edge = +1(按下沿)/-1(抬起沿)/0
void ec11_step(ec11_t *e, uint8_t pin_a, uint8_t pin_b, uint8_t sw_pressed,
               uint32_t now_ms, int8_t *out_delta, int8_t *out_sw_edge);

#ifdef __cplusplus
}
#endif

#endif // EC11_H
