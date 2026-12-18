// EC11 格雷码解码实现，见 ec11.h

#include "ec11.h"

// 格雷 -> 二进制相位；index = (A<<1)|B
// 选取映射使顺时针 11->01->00->10->11 对应相位 0->1->2->3->0（递增）
static const uint8_t kGrayToPhase[4] = { 2u, 1u, 3u, 0u };

void ec11_init(ec11_t *e, uint8_t init_a, uint8_t init_b, uint8_t init_sw_pressed) {
  if (e == 0) return;
  const uint8_t a = init_a ? 1u : 0u;
  const uint8_t b = init_b ? 1u : 0u;
  const uint8_t gray = (uint8_t)((a << 1) | b);
  e->gray_prev = gray;
  e->bin_prev = kGrayToPhase[gray];
  e->phase = 0;
  e->sw_candidate = init_sw_pressed ? 1u : 0u;
  e->sw_stable = e->sw_candidate;
  e->sw_since_ms = 0;
}

void ec11_step(ec11_t *e, uint8_t pin_a, uint8_t pin_b, uint8_t sw_pressed,
               uint32_t now_ms, int8_t *out_delta, int8_t *out_sw_edge) {
  if (out_delta)   *out_delta = 0;
  if (out_sw_edge) *out_sw_edge = 0;
  if (e == 0) return;

  const uint8_t a = pin_a ? 1u : 0u;
  const uint8_t b = pin_b ? 1u : 0u;
  const uint8_t gray = (uint8_t)((a << 1) | b);

  if (gray != e->gray_prev) {
    const uint8_t xorv = (uint8_t)(gray ^ e->gray_prev);
    // 只接受单 bit 翻转（格雷相邻态）；双 bit 同跳视为噪声/漏采样，忽略
    if (xorv == 1u || xorv == 2u) {
      const uint8_t bin = kGrayToPhase[gray];
      int d = (int)bin - (int)e->bin_prev;
      if (d > 2) d -= 4;
      else if (d < -2) d += 4;
      if (d == 1 || d == -1) {
        e->phase = (int8_t)(e->phase + d);
        if (e->phase >= 4) {
          if (out_delta) *out_delta = 1;
          e->phase = 0;
        } else if (e->phase <= -4) {
          if (out_delta) *out_delta = -1;
          e->phase = 0;
        }
      }
      e->gray_prev = gray;
      e->bin_prev = bin;
    }
  }

  const uint8_t sw = sw_pressed ? 1u : 0u;
  if (sw != e->sw_candidate) {
    e->sw_candidate = sw;
    e->sw_since_ms = now_ms;
  } else if (sw != e->sw_stable) {
    const uint32_t held = now_ms - e->sw_since_ms; // 无符号相减抗回绕
    if (held >= EC11_SW_DEBOUNCE_MS) {
      e->sw_stable = sw;
      if (out_sw_edge) *out_sw_edge = sw ? 1 : -1;
    }
  }
}
