#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/idf_additions.h"
#include "led_strip.h"
#include "ledstripfx.h"
#include "ledstripfx_internal.h"
#include <stdint.h>

static const char *TAG = "led-strip-task";

static led_task_ctx_t g_ledstrip_ctx = {0};

// Each render_* must write every pixel: the buffer still holds the previous
// image. Do not use led_strip_clear() here, it also sends black to the strip
static void led_render(led_task_ctx_t *ctx) {
  switch (ctx->active_fx) {
  case EFFECT_OFF:
    render_off(ctx);
    break;
  case EFFECT_RAINBOW:
    render_rainbow(ctx);
    break;
  case EFFECT_BLINK:
    render_blink(ctx);
    break;
  case EFFECT_PERCENT:
    render_percent_bar(ctx);
    break;
  case EFFECT_DUAL_PERCENT:
    render_dual_percent_bar(ctx);
    break;
  case EFFECT_SOLID:
    render_solid(ctx);
    break;
  case EFFECT_BREATHE:
    render_breathe(ctx);
    break;
  case EFFECT_COLOR_WIPE:
    render_wipe(ctx);
    break;
  case EFFECT_CHASE:
    render_chase(ctx);
    break;
  case EFFECT_SPIN:
    render_spin(ctx);
    break;
  case EFFECT_GRADIENT_SPIN:
    render_gradient_spin(ctx);
    break;
  case EFFECT_PULSE:
    render_pulse(ctx);
    break;
  }
}

// Presets are tuned for this: `speed` is what the clock gains every 16 ms. It
// is a unit, not the frame period: changing the frame rate must not touch it
#define ANIM_STEP_US 16000u

// Phases at which the clocks go back to 0
#define ANIM_PHASE_WRAP 1000000u
#define BAR_PHASE_WRAP 10000u

// Advance the clocks by the time really elapsed, not by one step per frame: the
// frame period depends on the FreeRTOS tick (16 ms is 10 ms at 100 Hz) and on
// the length of the strip
static void led_tick_animation(led_task_ctx_t *ctx, int64_t now_us) {
  uint64_t elapsed_us = (uint64_t)(now_us - ctx->last_tick_us);
  ctx->last_tick_us = now_us;

  ctx->clocks.age_us += elapsed_us;
  ctx->effect_ms = (uint32_t)(ctx->clocks.age_us / 1000);

  // accumulate in an integer: adding to a float stops working once the phase is
  // large (speed 4 froze after ~6 days of uptime)
  const uint32_t speed = ctx->active_fx_params.speed;
  ctx->clocks.anim = (ctx->clocks.anim + speed * elapsed_us) %
                     (255ull * ANIM_STEP_US * ANIM_PHASE_WRAP);
  ctx->anim_phase = (float)ctx->clocks.anim / (255.0f * ANIM_STEP_US);

  uint32_t bar_speed = (speed * speed) / 255;
  if (bar_speed < 1)
    bar_speed = 1;

  switch (ctx->active_fx) {
  case EFFECT_PERCENT:
  case EFFECT_DUAL_PERCENT:
    ctx->clocks.bar = (ctx->clocks.bar + bar_speed * elapsed_us) %
                      ((uint64_t)ANIM_STEP_US * BAR_PHASE_WRAP);
    ctx->bar_phase = (uint16_t)(ctx->clocks.bar / ANIM_STEP_US);
    ctx->needs_redraw = true;
    break;

  case EFFECT_RAINBOW:
  case EFFECT_BLINK:
  case EFFECT_BREATHE:
  case EFFECT_COLOR_WIPE:
  case EFFECT_CHASE:
  case EFFECT_SPIN:
  case EFFECT_GRADIENT_SPIN:
  case EFFECT_PULSE:
    ctx->needs_redraw = true;
    break;

  case EFFECT_SOLID:
  case EFFECT_OFF:
    break;
  }
}

// With `restart`, the animation starts from its beginning. Without, it goes on
// from where it is, with the new preset
static void led_apply_effect(led_task_ctx_t *ctx, const led_cmd_t *cmd,
                             bool restart) {
  ctx->active_fx = cmd->data.set_effect.effect;
  ctx->active_fx_params = cmd->data.set_effect.params;
  ctx->needs_redraw = true;

  if (restart) {
    ctx->clocks = (led_clocks_t){0};
    ctx->last_tick_us = esp_timer_get_time(); // the time before doesn't count
  }
}

static void led_handle_cmd(led_task_ctx_t *ctx, const led_cmd_t *cmd) {
  switch (cmd->id) {
  case LED_EV_SET_EFFECT:
    if (cmd->data.set_effect.with_limit) {
      // --- NEW TEMPORARY EFFECT ---

      // from the beginning: a short one may not last a full cycle. But the same
      // one sent again while it runs (knob turned fast) only lasts longer
      bool restart =
          !ctx->with_limit || ctx->active_fx != cmd->data.set_effect.effect;

      // temporary already running, dont override previous or it is lost
      if (!ctx->with_limit) {
        ctx->previous_fx_params = ctx->active_fx_params;
        ctx->previous_clocks = ctx->clocks;
      }

      ctx->with_limit = true;
      ctx->limit_end_us = esp_timer_get_time() +
                          (int64_t)cmd->data.set_effect.duration_ms * 1000;
      led_apply_effect(ctx, cmd, restart);
    } else {
      // --- NEW PERMANENT EFFECT ---

      if (ctx->with_limit) {
        // temporary already running, setting up for new effect when its done
        if (ctx->previous_fx_params.type != cmd->data.set_effect.effect) {
          ctx->previous_clocks = (led_clocks_t){0};
        }
        ctx->previous_fx_params = cmd->data.set_effect.params;
      } else {
        if (!ledstripfx_effect_preset_equal(&ctx->active_fx_params,
                                            &cmd->data.set_effect.params)) {
          // same effect with other settings: no restart, or it would jump at
          // each step of a speed or color slider
          led_apply_effect(ctx, cmd,
                           ctx->active_fx != cmd->data.set_effect.effect);
        }
      }
    }
    break;

  case LED_EV_SET_BRIGHTNESS:
    // not linear so x powers 3
    float x = cmd->data.set_brightness.brightness;

    if (x < 0.0f)
      x = 0.0f;
    if (x > 1.0f)
      x = 1.0f;

    // hybrid formula for non linear
    float brightness = (0.3f * x) + (0.7f * (x * x));
    int brightness_int = (int)(255 * brightness);

    if (x > 0.001f && brightness_int == 0) {
      brightness_int = 1;
    }

    ctx->brightness = (uint8_t)brightness_int;
    ctx->needs_redraw = true;
    break;

  case LED_EV_SET_PERCENT:
    // round to nearest (like dual percent), truncating loses one LED
    int percent_int = (int)((255.0f * cmd->data.set_percent.percent) + 0.5f);
    if (percent_int < 0)
      percent_int = 0;
    if (percent_int > 255)
      percent_int = 255;
    ctx->percent = (uint8_t)percent_int;
    ctx->needs_redraw = true;
    break;

  case LED_EV_SET_DUAL_PERCENT: {
    int percent_int1 =
        (int)((255.0f * cmd->data.set_dual_percent.percent1) + 0.5f);
    if (percent_int1 < 0)
      percent_int1 = 0;
    if (percent_int1 > 255)
      percent_int1 = 255;
    ctx->dual_percent1 = (uint8_t)percent_int1;

    int percent_int2 =
        (int)((255.0f * cmd->data.set_dual_percent.percent2) + 0.5f);
    if (percent_int2 < 0)
      percent_int2 = 0;
    if (percent_int2 > 255)
      percent_int2 = 255;
    ctx->dual_percent2 = (uint8_t)percent_int2;

    ctx->needs_redraw = true;
    break;
  }

  case LED_EV_STOP:
    ctx->running = false;
    break;
  }
}

static void led_strip_task(void *arg) {
  led_task_ctx_t *ctx = (led_task_ctx_t *)arg;
  assert(ctx != NULL);
  ctx->running = true;
  ctx->needs_redraw = true;
  ctx->last_tick_us = esp_timer_get_time();

  TickType_t xLastWakeTime = xTaskGetTickCount();
  TickType_t xFrequency = pdMS_TO_TICKS(ctx->frame_period_ms);
  if (xFrequency < 1)
    xFrequency = 1; // shorter than a tick: vTaskDelayUntil asserts on 0

  while (ctx->running) {
    led_cmd_t cmd;

    while (xQueueReceive(ctx->queue, &cmd, 0) == pdTRUE) {
      led_handle_cmd(ctx, &cmd);
    }

    int64_t now_us = esp_timer_get_time();

    if (ctx->with_limit && now_us >= ctx->limit_end_us) {
      // give the strip back to the previous effect, where it was
      ctx->with_limit = false;
      ctx->active_fx = ctx->previous_fx_params.type;
      ctx->active_fx_params = ctx->previous_fx_params;
      ctx->clocks = ctx->previous_clocks;
      ctx->needs_redraw = true;
    }

    // after the effect is chosen: computes the phases its render reads
    led_tick_animation(ctx, now_us);

    if (ctx->needs_redraw) {
      led_render(ctx);
      esp_err_t err = led_strip_refresh(ctx->strip);
      if (err != ESP_OK) {
        ESP_LOGE(TAG, "led_strip refresh error: %d", err);
      }
      ctx->needs_redraw = false;
    }

    vTaskDelayUntil(&xLastWakeTime, xFrequency);
  }

  led_strip_clear(ctx->strip);
  led_strip_refresh(ctx->strip);
  vTaskDelete(NULL);
}

bool led_strip_task_is_started(void) { return g_ledstrip_ctx.queue != NULL; }

esp_err_t led_strip_init_task(led_strip_handle_t strip_handle,
                              const ledstripfx_config_t *config) {
  // everything not set here starts at 0
  g_ledstrip_ctx = (led_task_ctx_t){
      .strip = strip_handle,
      .num_leds = config->num_leds,
      .brightness = config->brightness,
      .frame_period_ms = config->frame_period_ms ? config->frame_period_ms
                                                 : LEDSTRIP_REFRESH_RATE_MS,
  };

  g_ledstrip_ctx.queue =
      xQueueCreate(TASK_LEDSTRIP_QUEUE_SIZE, sizeof(led_cmd_t));
  if (g_ledstrip_ctx.queue == NULL) {
    return ESP_ERR_NO_MEM;
  }

  if (xTaskCreate(led_strip_task, "led_strip_task", TASK_LEDSTRIP_STACK_DEPTH,
                  &g_ledstrip_ctx, TASK_LEDSTRIP_PRIORITY,
                  &g_ledstrip_ctx.task) != pdPASS) {
    vQueueDelete(g_ledstrip_ctx.queue);
    g_ledstrip_ctx.queue = NULL; // not started: init can be tried again
    return ESP_ERR_NO_MEM;
  }
  return ESP_OK;
}

// False when the queue is full, or when ledstripfx_init() was not called or
// failed: FreeRTOS would abort on a NULL queue
static bool led_send_cmd(const led_cmd_t *cmd) {
  if (g_ledstrip_ctx.queue == NULL) {
    return false;
  }
  return xQueueSend(g_ledstrip_ctx.queue, cmd, 0) == pdTRUE;
}

// The only way in for a preset: what the effects rely on is checked here once
static bool led_send_effect(effect_preset_t fx, bool with_limit,
                            uint16_t duration_ms) {
  // the effects index colors[] up to color_count - 1
  if (fx.color_count > EFFECT_MAX_COLORS) {
    fx.color_count = EFFECT_MAX_COLORS;
  }

  led_cmd_t cmd = {
      .id = LED_EV_SET_EFFECT,
      .data.set_effect.params = fx,
      .data.set_effect.effect = fx.type,
      .data.set_effect.with_limit = with_limit,
      .data.set_effect.duration_ms = duration_ms,
  };
  return led_send_cmd(&cmd);
}

bool ledstripfx_set_effect(effect_preset_t fx) {
  return led_send_effect(fx, false, 0);
}

bool ledstripfx_set_effect_with_duration(effect_preset_t fx,
                                         uint16_t duration_ms) {
  return led_send_effect(fx, true, duration_ms);
}

bool ledstripfx_set_percent(float percent) {
  led_cmd_t cmd = {
      .id = LED_EV_SET_PERCENT,
      .data.set_percent.percent = percent,
  };
  return led_send_cmd(&cmd);
}

bool ledstripfx_set_dual_percent(float percent1, float percent2) {
  led_cmd_t cmd = {
      .id = LED_EV_SET_DUAL_PERCENT,
      .data.set_dual_percent.percent1 = percent1,
      .data.set_dual_percent.percent2 = percent2,
  };
  return led_send_cmd(&cmd);
}

bool ledstripfx_set_brightness(float brightness) {
  led_cmd_t cmd = {
      .id = LED_EV_SET_BRIGHTNESS,
      .data.set_brightness.brightness = brightness,
  };
  return led_send_cmd(&cmd);
}
