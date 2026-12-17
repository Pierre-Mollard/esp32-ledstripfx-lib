#include "esp_timer.h"
#include "freertos/idf_additions.h"
#include "led_strip.h"
#include "ledstripfx.h"
#include "ledstripfx_internal.h"
#include <stdint.h>

static led_task_ctx_t g_ledstrip_ctx = {0};

static void led_render(led_task_ctx_t *ctx) {
  led_strip_clear(ctx->strip);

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

static void led_tick_animation(led_task_ctx_t *ctx) {
  ctx->frame_no++;

  // accumulate in an integer: adding speed/255 to a float stops working once
  // the phase is large (speed 4 froze after ~6 days of uptime). Same wrap as
  // before, at phase 1000000
  ctx->anim_ticks += ctx->active_fx_params.speed;
  if (ctx->anim_ticks >= 255u * 1000000u) {
    ctx->anim_ticks -= 255u * 1000000u;
  }
  ctx->anim_phase = (float)ctx->anim_ticks / 255.0f;

  int tick_increment =
      (ctx->active_fx_params.speed * ctx->active_fx_params.speed) / 255;
  if (tick_increment < 1)
    tick_increment = 1;

  switch (ctx->active_fx) {
  case EFFECT_PERCENT:
  case EFFECT_DUAL_PERCENT:
    ctx->bar_phase += tick_increment;
    if (ctx->bar_phase > 10000) {
      ctx->bar_phase -= 10000;
    }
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

static void led_handle_cmd(led_task_ctx_t *ctx, const led_cmd_t *cmd) {
  switch (cmd->id) {
  case LED_EV_SET_EFFECT:
    if (cmd->data.set_effect.with_limit) {
      // --- NEW TEMPORARY EFFECT ---

      // temporary already running, dont override previous or it is lost
      if (!ctx->with_limit) {
        ctx->previous_fx_params = ctx->active_fx_params;
      }

      ctx->with_limit = true;
      ctx->duration_ms = cmd->data.set_effect.duration_ms;
      ctx->active_fx = cmd->data.set_effect.effect;
      ctx->active_fx_params = cmd->data.set_effect.params;
      ctx->effect_started_us = esp_timer_get_time();
      ctx->frame_no = 0;
      ctx->needs_redraw = true;
    } else {
      // --- NEW PERMANENT EFFECT ---

      if (ctx->with_limit) {
        // temporary already running, setting up for new effect when its done
        ctx->previous_fx_params = cmd->data.set_effect.params;
      } else {
        if (!ledstripfx_effect_preset_equal(&ctx->active_fx_params,
                                            &cmd->data.set_effect.params)) {
          ctx->active_fx = cmd->data.set_effect.effect;
          ctx->active_fx_params = cmd->data.set_effect.params;
          ctx->effect_started_us = esp_timer_get_time();
          ctx->frame_no = 0;
          ctx->needs_redraw = true;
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

  case LED_EV_SET_COLOR:
    ctx->color_rgb = cmd->data.set_color.color_rgb;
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
    ctx->percent = (uint8_t)percent_int1;

    int percent_int2 =
        (int)((255.0f * cmd->data.set_dual_percent.percent2) + 0.5f);
    if (percent_int2 < 0)
      percent_int2 = 0;
    if (percent_int2 > 255)
      percent_int2 = 255;
    ctx->secondary_percent = (uint8_t)percent_int2;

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
  ctx->effect_started_us = esp_timer_get_time();

  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xFrequency = pdMS_TO_TICKS(ctx->frame_period_ms);

  while (ctx->running) {
    led_cmd_t cmd;

    while (xQueueReceive(ctx->queue, &cmd, 0) == pdTRUE) {
      led_handle_cmd(ctx, &cmd);
    }

    led_tick_animation(ctx);

    if (ctx->with_limit) {
      int64_t time_spent = esp_timer_get_time() - ctx->effect_started_us;
      if (time_spent > (int64_t)ctx->duration_ms * 1000) {
        ctx->with_limit = false;
        cmd.id = LED_EV_SET_EFFECT;
        cmd.data.set_effect.with_limit = false;
        cmd.data.set_effect.effect = ctx->previous_fx_params.type;
        cmd.data.set_effect.params = ctx->previous_fx_params;
        led_handle_cmd(ctx, &cmd);
      }
    }

    if (ctx->needs_redraw) {
      led_render(ctx);
      led_strip_refresh(ctx->strip);
      ctx->needs_redraw = false;
    }

    vTaskDelayUntil(&xLastWakeTime, xFrequency);
  }

  led_strip_clear(ctx->strip);
  led_strip_refresh(ctx->strip);
  vTaskDelete(NULL);
}

void led_strip_init_task(led_strip_handle_t strip_handle,
                         uint8_t initial_brightness, uint16_t num_leds) {
  g_ledstrip_ctx.brightness = initial_brightness;
  g_ledstrip_ctx.num_leds = num_leds;
  g_ledstrip_ctx.frame_period_ms = LEDSTRIP_REFRESH_RATE_MS;
  g_ledstrip_ctx.frame_no = 0;
  g_ledstrip_ctx.color_rgb = 0;
  g_ledstrip_ctx.needs_redraw = false;
  g_ledstrip_ctx.percent = 0;
  g_ledstrip_ctx.running = false;
  g_ledstrip_ctx.strip = strip_handle;
  g_ledstrip_ctx.queue =
      xQueueCreate(TASK_LEDSTRIP_QUEUE_SIZE, sizeof(led_cmd_t));
  xTaskCreate(led_strip_task, "led_strip_task", TASK_LEDSTRIP_STACK_DEPTH,
              &g_ledstrip_ctx, TASK_LEDSTRIP_PRIORITY, &g_ledstrip_ctx.task);
}

bool ledstripfx_set_effect(effect_preset_t fx) {
  QueueHandle_t q = g_ledstrip_ctx.queue;
  led_cmd_t cmd = {
      .id = LED_EV_SET_EFFECT,
      .data.set_effect.params = fx,
      .data.set_effect.effect = fx.type,
      .data.set_effect.with_limit = false,
      .data.set_effect.duration_ms = 0,
  };
  return xQueueSend(q, &cmd, 0) == pdTRUE;
}

bool ledstripfx_set_effect_with_duration(effect_preset_t fx,
                                         uint16_t duration_ms) {
  QueueHandle_t q = g_ledstrip_ctx.queue;
  led_cmd_t cmd = {
      .id = LED_EV_SET_EFFECT,
      .data.set_effect.params = fx,
      .data.set_effect.effect = fx.type,
      .data.set_effect.with_limit = true,
      .data.set_effect.duration_ms = duration_ms,
  };
  return xQueueSend(q, &cmd, 0) == pdTRUE;
}

bool ledstripfx_set_percent(float percent) {
  QueueHandle_t q = g_ledstrip_ctx.queue;
  led_cmd_t cmd = {
      .id = LED_EV_SET_PERCENT,
      .data.set_percent.percent = percent,
  };
  return xQueueSend(q, &cmd, 0) == pdTRUE;
}

bool ledstripfx_set_dual_percent(float percent1, float percent2) {
  QueueHandle_t q = g_ledstrip_ctx.queue;
  led_cmd_t cmd = {
      .id = LED_EV_SET_DUAL_PERCENT,
      .data.set_dual_percent.percent1 = percent1,
      .data.set_dual_percent.percent2 = percent2,
  };
  return xQueueSend(q, &cmd, 0) == pdTRUE;
}

bool ledstripfx_set_brightness(float brightness) {
  QueueHandle_t q = g_ledstrip_ctx.queue;
  led_cmd_t cmd = {
      .id = LED_EV_SET_BRIGHTNESS,
      .data.set_brightness.brightness = brightness,
  };
  return xQueueSend(q, &cmd, 0) == pdTRUE;
}

bool ledstripfx_set_color(uint32_t color) {
  QueueHandle_t q = g_ledstrip_ctx.queue;
  led_cmd_t cmd = {
      .id = LED_EV_SET_COLOR,
      .data.set_color.color_rgb = color,
  };
  return xQueueSend(q, &cmd, 0) == pdTRUE;
}
