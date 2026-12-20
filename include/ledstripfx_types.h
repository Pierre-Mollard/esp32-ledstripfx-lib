#pragma once

#include "cJSON.h"
#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EFFECT_MAX_COLORS 3
#define EFFECT_MAX_PARAMS 4

typedef struct color {
  uint8_t r, g, b;

} color_t;
typedef enum {
  EFFECT_OFF = 0,
  EFFECT_SOLID,
  EFFECT_RAINBOW,
  EFFECT_BREATHE,
  EFFECT_BLINK,
  EFFECT_COLOR_WIPE,
  EFFECT_CHASE,
  EFFECT_SPIN,
  EFFECT_PULSE,
  EFFECT_GRADIENT_SPIN,
  EFFECT_PERCENT,
  EFFECT_DUAL_PERCENT,
} effect_type_t;

typedef enum {
  PALETTE_NONE = 0,
  PALETTE_RAINBOW,
  PALETTE_HEAT,
  PALETTE_OCEAN,
  PALETTE_FRENCH,
  PALETTE_CUSTOM,
} palette_type_t;

typedef struct {
  effect_type_t type;
  uint8_t speed;
  uint8_t intensity;
  uint8_t direction;
  uint8_t color_count;
  color_t colors[EFFECT_MAX_COLORS];
  palette_type_t palette;
  uint16_t params[EFFECT_MAX_PARAMS];
} effect_preset_t;

// Object comparisons
bool ledstripfx_effect_preset_equal(const effect_preset_t *a,
                                    const effect_preset_t *b);

// Parsers for single effect
esp_err_t ledstripfx_emit_effect_preset(cJSON *root, const char *key,
                                        const effect_preset_t *fx);
esp_err_t ledstripfx_parse_effect_preset(cJSON *item, effect_preset_t *out);

// Apply generic effect
bool ledstripfx_set_effect(effect_preset_t fx);
bool ledstripfx_set_effect_with_duration(effect_preset_t fx,
                                         uint16_t duration_ms);

#ifdef __cplusplus
}
#endif
