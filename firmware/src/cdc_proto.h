// @NFOCUT USB CDC 逐字节行协议解析器（纯 C99，可宿主机单测）
//
// 协议契约：docs/上位机CDC控制协议.md §1 & §4

#ifndef CDC_PROTO_H
#define CDC_PROTO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CDC_LINE_MAX 128u          // 含前缀，不含 '\n'
#define CDC_PREFIX   "@NFOCUT "    // 末尾一个空格

typedef enum {
  CDC_CMD_NONE = 0,
  CDC_CMD_PING,
  CDC_CMD_PROFILE,
  CDC_CMD_MODE,
  CDC_CMD_HAPTIC,
  CDC_CMD_RGB,
  CDC_CMD_RGBGET,
  CDC_CMD_KEYMAP,
  CDC_CMD_TELEM,
  CDC_CMD_HID,
  CDC_CMD_DIAG,
  CDC_CMD_REINIT,
  CDC_CMD_SAVE,
  CDC_CMD_RESET
} cdc_cmd_type_t;

typedef struct {
  uint8_t type;                    // cdc_cmd_type_t
  uint8_t profile;                 // PROFILE: 0/1
  uint8_t mode;                    // MODE: 0=JOG 1=SHTL 2=SCRL
  uint8_t telem;                   // TELEM: 0/1/2
  uint8_t hid_en;                  // HID: 0/1（默认 1）
  // HAPTIC：has_* 表示该键出现过
  uint8_t has_det, has_fric, has_deg, has_min, has_max;
  float   det, fric, deg;
  int32_t min_pos, max_pos;
  // RGB
  uint8_t bri;                     // 已校验 <= 90
  uint8_t has_zone;
  uint8_t clear_zone;              // 1=清除该分区自定义覆盖，恢复模式随动/默认
  uint8_t zone;
  uint8_t has_key;                 // 1=单键独立 RGB（0..12）
  uint8_t rgb_key;                 // 逻辑键号 0..12
  uint8_t r, g, b;
  // KEYMAP
  uint8_t  key;
  uint8_t  act_type;               // 0=KEY 1=WHEEL 2=MEDIA
  uint8_t  mod;
  uint16_t code;
} cdc_cmd_t;

typedef enum {
  CDC_FEED_NONE = 0,   // 还没凑成一行 / 非 @NFOCUT 行被丢弃
  CDC_FEED_CMD,        // out_cmd 有效
  CDC_FEED_ERR         // 已识别为 @NFOCUT 行但非法；err_stage/err_reason 已填充
} cdc_feed_result_t;

typedef struct {
  char     buf[CDC_LINE_MAX + 1u];
  uint16_t len;
  uint8_t  overflow;
} cdc_parser_t;

void cdc_parser_init(cdc_parser_t *p);
cdc_feed_result_t cdc_parser_feed(cdc_parser_t *p, uint8_t byte, cdc_cmd_t *out_cmd,
                                  const char **err_stage, const char **err_reason);

#ifdef __cplusplus
}
#endif

#endif // CDC_PROTO_H
