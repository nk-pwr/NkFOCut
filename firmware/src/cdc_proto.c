// @NFOCUT USB CDC 逐字节行协议解析器实现，见 cdc_proto.h

#include "cdc_proto.h"

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CDC_PREFIX_LEN 8u
#define CDC_MAX_TOKENS 16

static int set_err(const char **err_stage, const char **err_reason,
                   const char *stage, const char *reason) {
  if (err_stage)  *err_stage  = stage;
  if (err_reason) *err_reason = reason;
  return (int)CDC_FEED_ERR;
}

static int parse_u32_base(const char *s, int base, uint32_t max_val, uint32_t *out) {
  if (s == NULL || s[0] == '\0') return 0;
  // 拒绝前导空白或正负号
  if (s[0] == ' ' || s[0] == '\t' || s[0] == '+' || s[0] == '-') return 0;
  errno = 0;
  char *end = NULL;
  unsigned long v = strtoul(s, &end, base);
  if (errno != 0 || end == s || *end != '\0') return 0;
  if (v > (unsigned long)max_val) return 0;
  *out = (uint32_t)v;
  return 1;
}

static int parse_i32_dec(const char *s, int32_t *out) {
  if (s == NULL || s[0] == '\0') return 0;
  if (s[0] == ' ' || s[0] == '\t') return 0;
  errno = 0;
  char *end = NULL;
  long v = strtol(s, &end, 10);
  if (errno != 0 || end == s || *end != '\0') return 0;
  if (v < (long)INT32_MIN || v > (long)INT32_MAX) return 0;
  *out = (int32_t)v;
  return 1;
}

static int parse_float_range(const char *s, float min_v, float max_v, float *out) {
  if (s == NULL || s[0] == '\0') return 0;
  if (s[0] == ' ' || s[0] == '\t') return 0;
  errno = 0;
  char *end = NULL;
  float v = strtof(s, &end);
  if (errno != 0 || end == s || *end != '\0') return 0;
  if (!isfinite(v)) return 0;
  if (v < min_v || v > max_v) return 0;
  *out = v;
  return 1;
}

static int split_tokens(char *s, char *tokens[], int max_tokens) {
  int n = 0;
  char *p = s;
  while (*p != '\0') {
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '\0') break;
    if (n >= max_tokens) return -1;
    tokens[n++] = p;
    while (*p != '\0' && *p != ' ' && *p != '\t') p++;
    if (*p != '\0') {
      *p = '\0';
      p++;
    }
  }
  return n;
}

static cdc_feed_result_t parse_line(char *line, cdc_cmd_t *out_cmd,
                                    const char **err_stage, const char **err_reason) {
  if (strncmp(line, CDC_PREFIX, CDC_PREFIX_LEN) != 0) {
    return CDC_FEED_NONE;
  }

  cdc_cmd_t cmd;
  memset(&cmd, 0, sizeof(cmd));

  char *tokens[CDC_MAX_TOKENS];
  const int ntok = split_tokens(line + CDC_PREFIX_LEN, tokens, CDC_MAX_TOKENS);
  if (ntok <= 0) {
    return (cdc_feed_result_t)set_err(err_stage, err_reason, "UNKNOWN", "bad_cmd");
  }

  const char *verb = tokens[0];

  if (strcmp(verb, "PING") == 0) {
    if (ntok != 1) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "PING", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_PING;
  } else if (strcmp(verb, "SAVE") == 0) {
    if (ntok != 1) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "SAVE", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_SAVE;
  } else if (strcmp(verb, "RESET") == 0) {
    if (ntok != 1) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "RESET", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_RESET;
  } else if (strcmp(verb, "DIAG") == 0) {
    if (ntok != 1) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "DIAG", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_DIAG;
  } else if (strcmp(verb, "REINIT") == 0) {
    if (ntok != 1) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "REINIT", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_REINIT;
  } else if (strcmp(verb, "PROFILE") == 0) {
    uint32_t v = 0;
    if (ntok != 2 || !parse_u32_base(tokens[1], 10, 1u, &v)) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "PROFILE", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_PROFILE;
    cmd.profile = (uint8_t)v;
  } else if (strcmp(verb, "MODE") == 0) {
    if (ntok != 2) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "MODE", "invalid_arg");
    }
    if (strcmp(tokens[1], "JOG") == 0)       cmd.mode = 0u;
    else if (strcmp(tokens[1], "SHTL") == 0) cmd.mode = 1u;
    else if (strcmp(tokens[1], "SCRL") == 0) cmd.mode = 2u;
    else {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "MODE", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_MODE;
  } else if (strcmp(verb, "TELEM") == 0) {
    uint32_t v = 0;
    if (ntok != 2 || !parse_u32_base(tokens[1], 10, 2u, &v)) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "TELEM", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_TELEM;
    cmd.telem = (uint8_t)v;
  } else if (strcmp(verb, "HID") == 0) {
    uint32_t v = 0;
    if (ntok != 2 || !parse_u32_base(tokens[1], 10, 1u, &v)) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "HID", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_HID;
    cmd.hid_en = (uint8_t)v;
  } else if (strcmp(verb, "HAPTIC") == 0) {
    if (ntok < 2) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "HAPTIC", "invalid_arg");
    }
    for (int i = 1; i < ntok; i++) {
      char *eq = strchr(tokens[i], '=');
      if (eq == NULL || eq == tokens[i] || eq[1] == '\0') {
        return (cdc_feed_result_t)set_err(err_stage, err_reason, "HAPTIC", "invalid_arg");
      }
      *eq = '\0';
      const char *k = tokens[i];
      const char *v = eq + 1;
      if (strcmp(k, "det") == 0) {
        if (!parse_float_range(v, 0.0f, 5.0f, &cmd.det)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "HAPTIC", "invalid_arg");
        }
        cmd.has_det = 1u;
      } else if (strcmp(k, "fric") == 0) {
        if (!parse_float_range(v, 0.0f, 2.0f, &cmd.fric)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "HAPTIC", "invalid_arg");
        }
        cmd.has_fric = 1u;
      } else if (strcmp(k, "deg") == 0) {
        if (!parse_float_range(v, 0.5f, 45.0f, &cmd.deg)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "HAPTIC", "invalid_arg");
        }
        cmd.has_deg = 1u;
      } else if (strcmp(k, "min") == 0) {
        if (!parse_i32_dec(v, &cmd.min_pos)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "HAPTIC", "invalid_arg");
        }
        cmd.has_min = 1u;
      } else if (strcmp(k, "max") == 0) {
        if (!parse_i32_dec(v, &cmd.max_pos)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "HAPTIC", "invalid_arg");
        }
        cmd.has_max = 1u;
      } else {
        return (cdc_feed_result_t)set_err(err_stage, err_reason, "HAPTIC", "invalid_arg");
      }
    }
    if (!(cmd.has_det || cmd.has_fric || cmd.has_deg || cmd.has_min || cmd.has_max)) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "HAPTIC", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_HAPTIC;
  } else if (strcmp(verb, "RGBGET") == 0) {
    if (ntok != 1) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGBGET", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_RGBGET;
  } else if (strcmp(verb, "RGB") == 0) {
    if (ntok < 2) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
    }
    uint8_t has_bri = 0, has_z = 0, has_k = 0, has_r = 0, has_g = 0, has_b = 0, has_auto = 0;
    for (int i = 1; i < ntok; i++) {
      char *eq = strchr(tokens[i], '=');
      if (eq == NULL || eq == tokens[i] || eq[1] == '\0') {
        return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
      }
      *eq = '\0';
      const char *k = tokens[i];
      const char *v = eq + 1;
      uint32_t num = 0;
      if (strcmp(k, "bri") == 0) {
        if (!parse_u32_base(v, 10, 90u, &num)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
        }
        cmd.bri = (uint8_t)num;
        has_bri = 1u;
      } else if (strcmp(k, "zone") == 0) {
        if (!parse_u32_base(v, 10, 4u, &num)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
        }
        cmd.zone = (uint8_t)num;
        has_z = 1u;
      } else if (strcmp(k, "key") == 0) {
        if (!parse_u32_base(v, 10, 12u, &num)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
        }
        cmd.rgb_key = (uint8_t)num;
        has_k = 1u;
      } else if (strcmp(k, "auto") == 0) {
        if (!parse_u32_base(v, 10, 1u, &num) || num != 1u) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
        }
        has_auto = 1u;
      } else if (strcmp(k, "r") == 0) {
        if (!parse_u32_base(v, 10, 255u, &num)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
        }
        cmd.r = (uint8_t)num;
        has_r = 1u;
      } else if (strcmp(k, "g") == 0) {
        if (!parse_u32_base(v, 10, 255u, &num)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
        }
        cmd.g = (uint8_t)num;
        has_g = 1u;
      } else if (strcmp(k, "b") == 0) {
        if (!parse_u32_base(v, 10, 255u, &num)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
        }
        cmd.b = (uint8_t)num;
        has_b = 1u;
      } else {
        return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
      }
    }
    if (has_z && has_k) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
    }
    const uint8_t any_rgb = (uint8_t)(has_r | has_g | has_b);
    if (!has_bri) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
    }
    if (has_auto) {
      if (!has_z || has_k || any_rgb) {
        return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
      }
      cmd.has_zone   = 1u;
      cmd.clear_zone = 1u;
    } else {
      const uint8_t has_target = (uint8_t)(has_z | has_k);
      const uint8_t any_color  = (uint8_t)(has_target | any_rgb);
      const uint8_t all_color  = (uint8_t)(has_target & has_r & has_g & has_b);
      if (any_color && !all_color) {
        return (cdc_feed_result_t)set_err(err_stage, err_reason, "RGB", "invalid_arg");
      }
      cmd.has_zone = (uint8_t)(has_z & all_color);
      cmd.has_key  = (uint8_t)(has_k & all_color);
    }
    cmd.type = (uint8_t)CDC_CMD_RGB;
  } else if (strcmp(verb, "KEYMAP") == 0) {
    if (ntok < 5) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "KEYMAP", "invalid_arg");
    }
    uint8_t has_key = 0, has_type = 0, has_mod = 0, has_code = 0;
    for (int i = 1; i < ntok; i++) {
      char *eq = strchr(tokens[i], '=');
      if (eq == NULL || eq == tokens[i] || eq[1] == '\0') {
        return (cdc_feed_result_t)set_err(err_stage, err_reason, "KEYMAP", "invalid_arg");
      }
      *eq = '\0';
      const char *k = tokens[i];
      const char *v = eq + 1;
      uint32_t num = 0;
      if (strcmp(k, "key") == 0) {
        if (!parse_u32_base(v, 10, 12u, &num)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "KEYMAP", "invalid_arg");
        }
        cmd.key = (uint8_t)num;
        has_key = 1u;
      } else if (strcmp(k, "type") == 0) {
        if (strcmp(v, "KEY") == 0)        cmd.act_type = 0u;
        else if (strcmp(v, "WHEEL") == 0) cmd.act_type = 1u;
        else if (strcmp(v, "MEDIA") == 0) cmd.act_type = 2u;
        else {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "KEYMAP", "invalid_arg");
        }
        has_type = 1u;
      } else if (strcmp(k, "mod") == 0) {
        if (!parse_u32_base(v, 16, 0xFFu, &num)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "KEYMAP", "invalid_arg");
        }
        cmd.mod = (uint8_t)num;
        has_mod = 1u;
      } else if (strcmp(k, "code") == 0) {
        if (!parse_u32_base(v, 16, 0xFFFFu, &num)) {
          return (cdc_feed_result_t)set_err(err_stage, err_reason, "KEYMAP", "invalid_arg");
        }
        cmd.code = (uint16_t)num;
        has_code = 1u;
      } else {
        return (cdc_feed_result_t)set_err(err_stage, err_reason, "KEYMAP", "invalid_arg");
      }
    }
    if (!(has_key && has_type && has_mod && has_code)) {
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "KEYMAP", "invalid_arg");
    }
    cmd.type = (uint8_t)CDC_CMD_KEYMAP;
  } else {
    return (cdc_feed_result_t)set_err(err_stage, err_reason, "UNKNOWN", "bad_cmd");
  }

  if (out_cmd) *out_cmd = cmd;
  return CDC_FEED_CMD;
}

void cdc_parser_init(cdc_parser_t *p) {
  if (p == NULL) return;
  memset(p, 0, sizeof(*p));
}

cdc_feed_result_t cdc_parser_feed(cdc_parser_t *p, uint8_t byte, cdc_cmd_t *out_cmd,
                                  const char **err_stage, const char **err_reason) {
  if (p == NULL) return CDC_FEED_NONE;

  if (byte == (uint8_t)'\n') {
    if (p->overflow) {
      p->len = 0u;
      p->overflow = 0u;
      return (cdc_feed_result_t)set_err(err_stage, err_reason, "OVERFLOW", "line_too_long");
    }
    if (p->len > 0u && p->buf[p->len - 1u] == '\r') {
      p->len--;
    }
    p->buf[p->len] = '\0';
    p->len = 0u;
    return parse_line(p->buf, out_cmd, err_stage, err_reason);
  }

  if (p->overflow) {
    return CDC_FEED_NONE;
  }

  if (p->len >= CDC_LINE_MAX) {
    p->overflow = 1u;
    return CDC_FEED_NONE;
  }

  // 防止行内嵌入 NUL 截断后续文本解析
  p->buf[p->len++] = (byte == 0u) ? ' ' : (char)byte;
  return CDC_FEED_NONE;
}
