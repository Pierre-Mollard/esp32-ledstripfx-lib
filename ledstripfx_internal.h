#pragma once

#include "freertos/idf_additions.h"
#include "esp_err.h"
#include "led_strip_types.h"
#include "ledstripfx.h"
#include "ledstripfx_types.h"
#include <stdint.h>

typedef enum {
  LED_EV_SET_EFFECT,
  LED_EV_SET_BRIGHTNESS,
  LED_EV_SET_COLOR,
  LED_EV_SET_PERCENT,
  LED_EV_SET_DUAL_PERCENT,
  LED_EV_STOP
} led_event_t;

typedef struct {
  led_event_t id;
  union {
    struct {
      effect_type_t effect;
      effect_preset_t params;
      bool with_limit;
      uint16_t duration_ms;
    } set_effect;
    struct {
      float brightness;
    } set_brightness;
    struct {
      uint32_t color_rgb;
    } set_color;
    struct {
      float percent;
    } set_percent;
    struct {
      float percent1;
      float percent2;
    } set_dual_percent;
  } data;
} led_cmd_t;

typedef struct {
  led_strip_handle_t strip;
  QueueHandle_t queue;
  TaskHandle_t task;
  uint16_t num_leds;

  effect_type_t active_fx;
  effect_preset_t active_fx_params;
  effect_preset_t previous_fx_params;
  bool with_limit;
  uint16_t duration_ms;

  uint8_t brightness;
  uint32_t color_rgb;

  uint8_t percent;
  uint8_t secondary_percent;

  // Animation clocks, see led_tick_animation(). The effects read the phases
  int64_t last_tick_us;
  uint64_t anim_clock; // exact: + speed per us
  float anim_phase;    // + speed / 255 every 16 ms
  uint64_t bar_clock;  // exact: + speed^2 / 255 per us
  uint16_t bar_phase;  // 0 to 9999, + speed^2 / 255 every 16 ms

  uint32_t effect_ms; // time since the effect started
  int64_t effect_started_us;
  bool needs_redraw;
  uint32_t frame_period_ms;
  bool running;
} led_task_ctx_t;

bool led_strip_task_is_started(void);

// The strip stays owned by the caller when it fails
esp_err_t led_strip_init_task(led_strip_handle_t strip_handle,
                              const ledstripfx_config_t *config);

void render_rainbow(led_task_ctx_t *ctx);
void render_percent_bar(led_task_ctx_t *ctx);
void render_dual_percent_bar(led_task_ctx_t *ctx);
void render_pulse(led_task_ctx_t *ctx);
void render_spin(led_task_ctx_t *ctx);
void render_gradient_spin(led_task_ctx_t *ctx);
void render_chase(led_task_ctx_t *ctx);
void render_wipe(led_task_ctx_t *ctx);
void render_blink(led_task_ctx_t *ctx);
void render_breathe(led_task_ctx_t *ctx);
void render_solid(led_task_ctx_t *ctx);
void render_off(led_task_ctx_t *ctx);
