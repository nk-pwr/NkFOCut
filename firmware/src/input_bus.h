// 13 键直扫矩阵 + 外部串口位图双源合流与消抖（纯 C99，可宿主机单测）
//
// 口径：docs/上位机CDC控制协议.md §2（逻辑键号 / 两路位图映射 / 3s 超时）
// 不依赖 Arduino / FreeRTOS，可直接被 ESP32 主循环与宿主机单测复用。

#ifndef INPUT_BUS_H
#define INPUT_BUS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INPUT_DEBOUNCE_MS     5u
#define INPUT_UART_TIMEOUT_MS 3000u
#define INPUT_MATRIX_MASK     0x1FFFu  // 13 位逻辑键位图

typedef enum {
  LK_7 = 0,      // Matrix (R0,C0) | ExtKbd bit 4
  LK_8 = 1,      // Matrix (R0,C1) | ExtKbd bit 5
  LK_9 = 2,      // Matrix (R0,C2) | ExtKbd bit 6
  LK_PLUS = 3,   // Matrix (R0,C3) | ExtKbd bit 7  (2U 竖)
  LK_4 = 4,      // Matrix (R1,C0) | ExtKbd bit 8
  LK_5 = 5,      // Matrix (R1,C1) | ExtKbd bit 9
  LK_6 = 6,      // Matrix (R1,C2) | ExtKbd bit 10
  LK_1 = 7,      // Matrix (R2,C0) | ExtKbd bit 12
  LK_2 = 8,      // Matrix (R2,C1) | ExtKbd bit 13
  LK_3 = 9,      // Matrix (R2,C2) | ExtKbd bit 14
  LK_ENTER = 10, // Matrix (R2,C3) | ExtKbd bit 18 (2U 竖)
  LK_0 = 11,     // Matrix (R3,C0) | ExtKbd bit 16 (2U 横)
  LK_DOT = 12,   // Matrix (R3,C2) | ExtKbd bit 17
  LK_COUNT = 13
} logical_key_id_t;

typedef struct {
  // 对外只读状态（主循环消费）
  uint16_t matrix_stable_mask; // 13 位，直扫矩阵消抖后
  uint16_t uart_mask;          // 13 位，外部串口位图转换后
  uint32_t uart_last_ms;       // 最近一帧外部位图或心跳时间
  uint8_t  uart_online;        // 1 = 外部串口源在线
  uint16_t merged_mask;        // 上一拍合流结果，用于求差

  // 每键独立消抖内部状态：候选值与候选首次出现时刻（>=5ms 才落稳定态）
  uint8_t  candidate[LK_COUNT];
  uint32_t candidate_since[LK_COUNT];
} input_bus_t;

void input_bus_init(input_bus_t *b);

// raw_4x4_bitmap: bit = row * 4 + col，1 = 按下；空位 (1,3)/(3,1)/(3,3) 忽略
void input_bus_feed_matrix_raw(input_bus_t *b, uint16_t raw_4x4_bitmap, uint32_t now_ms);

// ext_20bit: 外部协处理器 20 位位图；保留位 0..3 与空位 11/15/19 忽略
void input_bus_feed_ext_bitmap(input_bus_t *b, uint32_t ext_20bit, uint32_t now_ms);

// 收到外部心跳帧：刷新在线时间戳（在线态置 1，位图保持原值）
void input_bus_feed_ext_heartbeat(input_bus_t *b, uint32_t now_ms);

// 超时判定 + 双源 OR 合流 + 求差输出：先列抬起键，再列按下键
void input_bus_step(input_bus_t *b, uint32_t now_ms,
                    uint8_t *out_pressed, int *n_pressed,
                    uint8_t *out_released, int *n_released);

uint16_t input_bus_merged_mask(const input_bus_t *b);
uint8_t  input_bus_uart_online(const input_bus_t *b);

#ifdef __cplusplus
}
#endif

#endif // INPUT_BUS_H
