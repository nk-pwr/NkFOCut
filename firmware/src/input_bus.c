// 13 键双源合流实现，见 input_bus.h

#include "input_bus.h"

// 4×4 原始位 (row*4+col) -> 13 键逻辑位；-1 = 空位忽略
static const int8_t kMatrixBitToLogicalKey[16] = {
   0,  1,  2,  3,  // row0: 7, 8, 9, +
   4,  5,  6, -1,  // row1: 4, 5, 6, (空)
   7,  8,  9, 10,  // row2: 1, 2, 3, Enter
  11, -1, 12, -1,  // row3: 0, (空), ., (空)
};

// 外部串口 20 位位图 -> 13 键逻辑位；保留位 0..3 与空位 11/15/19 忽略
static const int8_t kExtBitToLogicalKey[20] = {
  -1, -1, -1, -1,  // bit 0..3 保留忽略
   0,  1,  2,  3,  // bit 4..7  : 7, 8, 9, +
   4,  5,  6, -1,  // bit 8..11 : 4, 5, 6, (11 空)
   7,  8,  9, -1,  // bit 12..15: 1, 2, 3, (15 空)
  11, 12, 10, -1,  // bit 16..19: 0=11, .=12, Enter=10, (19 空)
};

void input_bus_init(input_bus_t *b) {
  if (b == 0) return;
  b->matrix_stable_mask = 0;
  b->uart_mask = 0;
  b->uart_last_ms = 0;
  b->uart_online = 0;
  b->merged_mask = 0;
  for (int i = 0; i < LK_COUNT; i++) {
    b->candidate[i] = 0;
    b->candidate_since[i] = 0;
  }
}

// 每颗逻辑键独立 >=5ms 稳定时间消抖。now_ms 无符号相减天然抗 uint32 回绕。
static uint16_t debounce_matrix(input_bus_t *b, uint16_t raw13, uint32_t now_ms) {
  uint16_t stable = b->matrix_stable_mask;
  for (int i = 0; i < LK_COUNT; i++) {
    const uint8_t raw = (uint8_t)((raw13 >> i) & 1u);
    const uint8_t was = (uint8_t)((stable >> i) & 1u);
    if (raw != b->candidate[i]) {
      b->candidate[i] = raw;
      b->candidate_since[i] = now_ms;
    } else if (raw != was) {
      const uint32_t held = now_ms - b->candidate_since[i];
      if (held >= INPUT_DEBOUNCE_MS) {
        if (raw) stable |= (uint16_t)(1u << i);
        else     stable &= (uint16_t)~(1u << i);
      }
    }
  }
  return (uint16_t)(stable & INPUT_MATRIX_MASK);
}

void input_bus_feed_matrix_raw(input_bus_t *b, uint16_t raw_4x4_bitmap, uint32_t now_ms) {
  if (b == 0) return;
  uint16_t raw13 = 0;
  for (int bit = 0; bit < 16; bit++) {
    if (!((raw_4x4_bitmap >> bit) & 1u)) continue;
    const int8_t lk = kMatrixBitToLogicalKey[bit];
    if (lk >= 0) raw13 |= (uint16_t)(1u << lk);
  }
  b->matrix_stable_mask = debounce_matrix(b, raw13, now_ms);
}

void input_bus_feed_ext_bitmap(input_bus_t *b, uint32_t ext_20bit, uint32_t now_ms) {
  if (b == 0) return;
  uint16_t mask = 0;
  for (int bit = 0; bit < 20; bit++) {
    if (!((ext_20bit >> bit) & 1u)) continue;
    const int8_t lk = kExtBitToLogicalKey[bit];
    if (lk >= 0) mask |= (uint16_t)(1u << lk);
  }
  b->uart_mask = (uint16_t)(mask & INPUT_MATRIX_MASK);
  b->uart_last_ms = now_ms;
  b->uart_online = 1;
}

void input_bus_feed_ext_heartbeat(input_bus_t *b, uint32_t now_ms) {
  if (b == 0) return;
  b->uart_last_ms = now_ms;
  b->uart_online = 1;
}

void input_bus_step(input_bus_t *b, uint32_t now_ms,
                    uint8_t *out_pressed, int *n_pressed,
                    uint8_t *out_released, int *n_released) {
  int np = 0;
  int nr = 0;
  if (b == 0) {
    if (n_pressed)  *n_pressed = 0;
    if (n_released) *n_released = 0;
    return;
  }

  // 外部串口超时只清 uart_mask，绝不影响本地 matrix_stable_mask
  if (b->uart_online && (uint32_t)(now_ms - b->uart_last_ms) > INPUT_UART_TIMEOUT_MS) {
    b->uart_online = 0;
    b->uart_mask = 0;
  }

  const uint16_t merged =
      (uint16_t)((b->matrix_stable_mask | b->uart_mask) & INPUT_MATRIX_MASK);
  const uint16_t changed = (uint16_t)(b->merged_mask ^ merged);

  // 先输出抬起，再输出按下：调用方按此顺序更新长按集合，避免同键被误判重入
  for (int id = 0; id < LK_COUNT; id++) {
    const uint16_t bit = (uint16_t)(1u << id);
    if ((changed & bit) && !(merged & bit)) {
      if (out_released) out_released[nr] = (uint8_t)id;
      nr++;
    }
  }
  for (int id = 0; id < LK_COUNT; id++) {
    const uint16_t bit = (uint16_t)(1u << id);
    if ((changed & bit) && (merged & bit)) {
      if (out_pressed) out_pressed[np] = (uint8_t)id;
      np++;
    }
  }

  b->merged_mask = merged;
  if (n_pressed)  *n_pressed = np;
  if (n_released) *n_released = nr;
}

uint16_t input_bus_merged_mask(const input_bus_t *b) {
  return b ? b->merged_mask : 0u;
}

uint8_t input_bus_uart_online(const input_bus_t *b) {
  return b ? b->uart_online : 0u;
}
