#pragma once

#include "freertos/idf_additions.h"
#include "led_strip_types.h"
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
  uint16_t bar_phase;
  uint32_t anim_ticks; // exact clock: + speed per frame (255 = 1.0 phase)
  float anim_phase;    // anim_ticks / 255, what the effects read

  uint32_t frame_no;
  int64_t effect_started_us;
  bool needs_redraw;
  uint32_t frame_period_ms;
  bool running;
} led_task_ctx_t;

void led_strip_init_task(led_strip_handle_t strip_handle,
                         uint8_t initial_brightness, uint16_t num_leds);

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
