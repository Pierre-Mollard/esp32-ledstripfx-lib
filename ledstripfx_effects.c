#include "esp_err.h"
#include "esp_log.h"
#include "led_strip.h"
#include "ledstripfx_internal.h"
#include <math.h>
#include <stdint.h>

static const char *TAG = "led-strip-effects";

static uint8_t clamp_u8(int v) {
  if (v < 0)
    return 0;
  if (v > 255)
    return 255;
  return (uint8_t)v;
}

static void hsv_to_rgb(uint16_t h, uint8_t s, uint8_t v, uint8_t *r, uint8_t *g,
                       uint8_t *b) {
  h %= 360;

  uint8_t region = h / 60;
  uint8_t remainder = (h % 60) * 255 / 60;

  uint8_t p = (uint16_t)v * (255 - s) / 255;
  uint8_t q = (uint16_t)v * (255 - ((uint16_t)s * remainder / 255)) / 255;
  uint8_t t =
      (uint16_t)v * (255 - ((uint16_t)s * (255 - remainder) / 255)) / 255;

  switch (region) {
  case 0:
    *r = v;
    *g = t;
    *b = p;
    break;
  case 1:
    *r = q;
    *g = v;
    *b = p;
    break;
  case 2:
    *r = p;
    *g = v;
    *b = t;
    break;
  case 3:
    *r = p;
    *g = q;
    *b = v;
    break;
  case 4:
    *r = t;
    *g = p;
    *b = v;
    break;
  default:
    *r = v;
    *g = p;
    *b = q;
    break;
  }
}

static void rgb_scale(uint8_t brightness, uint8_t *r, uint8_t *g, uint8_t *b) {
  // Cast to uint32_t to ensure 255*255 doesn't overflow a smaller intermediate
  // type
  *r = (uint8_t)(((uint32_t)(*r) * brightness) / 255);
  *g = (uint8_t)(((uint32_t)(*g) * brightness) / 255);
  *b = (uint8_t)(((uint32_t)(*b) * brightness) / 255);
}

// Maps a 0-255 index to an RGB color based on the active palette
void get_palette_color(led_task_ctx_t *ctx, uint8_t index, uint8_t *r,
                       uint8_t *g, uint8_t *b) {
  uint8_t pal = ctx->active_fx_params.palette;

  if (pal == PALETTE_RAINBOW) {
    hsv_to_rgb((index * 360) / 255, 255, 255, r, g, b);
    return;
  } else if (pal == PALETTE_HEAT) {
    if (index < 85) {
      *r = index * 3;
      *g = 0;
      *b = 0;
    } else if (index < 170) {
      *r = 255;
      *g = (index - 85) * 3;
      *b = 0;
    } else {
      *r = 255;
      *g = 255;
      *b = clamp_u8((index - 170) * 3);
    }
    return;
  } else if (pal == PALETTE_OCEAN) {
    if (index < 85) {
      *r = 0;
      *g = 0;
      *b = 128 + (index * 127) / 85;
    } else if (index < 170) {
      *r = 0;
      *g = (index - 85) * 3;
      *b = 255;
    } else {
      *r = clamp_u8((index - 170) * 3);
      *g = 255;
      *b = 255;
    }
    return;
  } else if (pal == PALETTE_FRENCH) {
    if (index < 128) {
      *r = (index * 255) / 127;
      *g = (index * 255) / 127;
      *b = 255;
    } else {
      *r = 255;
      *g = 255 - ((index - 128) * 255) / 127;
      *b = 255 - ((index - 128) * 255) / 127;
    }
    return;
  }

  // CUSTOM PALETTE BLENDING
  int active_colors = ctx->active_fx_params.color_count;
  if (active_colors <= 1) {
    *r = ctx->active_fx_params.colors[0].r;
    *g = ctx->active_fx_params.colors[0].g;
    *b = ctx->active_fx_params.colors[0].b;
    return;
  }

  int zone_len = 256 / active_colors;
  if (zone_len == 0)
    zone_len = 1;

  int current_zone = index / zone_len;
  if (current_zone >= active_colors)
    current_zone = active_colors - 1;

  int next_zone = (current_zone + 1) % active_colors;
  // distance from the start of the (possibly clamped) zone, so the last zone
  // keeps blending up to the end (index 255 used to jump back to its color)
  int dist_in_zone = index - (current_zone * zone_len);
  int blend = (dist_in_zone * 255) / zone_len;
  if (blend > 255)
    blend = 255;

  uint8_t r1 = ctx->active_fx_params.colors[current_zone].r;
  uint8_t g1 = ctx->active_fx_params.colors[current_zone].g;
  uint8_t b1 = ctx->active_fx_params.colors[current_zone].b;

  uint8_t r2 = ctx->active_fx_params.colors[next_zone].r;
  uint8_t g2 = ctx->active_fx_params.colors[next_zone].g;
  uint8_t b2 = ctx->active_fx_params.colors[next_zone].b;

  // Cast to (int) before subtracting to prevent unsigned underflow!
  // If r2 is 0 and r1 is 255, without the (int) cast, (0 - 255) = 1.
  *r = clamp_u8(r1 + (((int)r2 - (int)r1) * blend) / 255);
  *g = clamp_u8(g1 + (((int)g2 - (int)g1) * blend) / 255);
  *b = clamp_u8(b1 + (((int)b2 - (int)b1) * blend) / 255);
}

void get_discrete_color(led_task_ctx_t *ctx, int color_idx, uint8_t *r,
                        uint8_t *g, uint8_t *b) {
  if (ctx->active_fx_params.palette == PALETTE_CUSTOM ||
      ctx->active_fx_params.palette == PALETTE_NONE) {
    *r = ctx->active_fx_params.colors[color_idx].r;
    *g = ctx->active_fx_params.colors[color_idx].g;
    *b = ctx->active_fx_params.colors[color_idx].b;
    return;
  }

  int active_colors = ctx->active_fx_params.color_count;
  if (active_colors < 1)
    active_colors = 1;

  uint8_t palette_index = 0;
  if (active_colors == 1) {
    palette_index = 128;
  } else {
    palette_index = (color_idx * 255) / (active_colors - 1);
  }

  get_palette_color(ctx, palette_index, r, g, b);
}

static uint8_t process_global_brightness(led_task_ctx_t *ctx) {
  if (ctx == NULL)
    return 5;

  int base = ctx->brightness;
  if (base < 0)
    base = 0;
  if (base > 255)
    base = 255;

  base = (base * ctx->active_fx_params.intensity) / 255;
  if (base < 0)
    base = 0;
  if (base > 255)
    base = 255;

  return (uint8_t)base;
}

// generic param 0 is used to define the exponant/sharpness
void render_pulse(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %d", err);
    return;
  }

  uint8_t base = process_global_brightness(ctx);

  int active_colors = ctx->active_fx_params.color_count;
  if (active_colors < 1)
    active_colors = 1;

  // Sharpness (param 0)
  int sharpness = ctx->active_fx_params.params[0];
  if (sharpness < 1)
    sharpness = 1;
  if (sharpness > 4)
    sharpness = 4;

  // 60Hz Speed Calculation & Angle
  float angle =
      ctx->anim_phase * 0.15f; // Adjust 0.15f to tune the baseline speed

  float time_in_cycle = fmodf(angle, M_PI);

  // Base sine wave (0 to 1)
  float sin_val = sinf(time_in_cycle);
  float pulse_val = sin_val * sin_val; // ^2 (Base Sharpness 1)

  // Apply extra sharpness exponents
  for (int i = 1; i < sharpness; i++) {
    pulse_val = pulse_val * pulse_val;
  }

  // Calculate the current pulse cycle (used for swapping colors)
  int cycle = (int)(angle / M_PI);

  uint8_t current_brightness = (uint8_t)(pulse_val * base);

  // Pre-calculate the custom discrete color outside the loop (if needed)
  uint8_t custom_r = 0, custom_g = 0, custom_b = 0;
  if (ctx->active_fx_params.palette == PALETTE_CUSTOM ||
      ctx->active_fx_params.palette == PALETTE_NONE) {

    int color_idx = cycle % active_colors;
    if (ctx->active_fx_params.direction) {
      color_idx = (active_colors - 1) - color_idx;
    }
    get_discrete_color(ctx, color_idx, &custom_r, &custom_g, &custom_b);
  }

  for (int i = 0; i < ctx->num_leds; i++) {
    uint8_t r = 0, g = 0, b = 0;

    if (ctx->active_fx_params.palette == PALETTE_CUSTOM ||
        ctx->active_fx_params.palette == PALETTE_NONE) {
      // --- CUSTOM PALETTE (Solid Pulse) ---
      r = custom_r;
      g = custom_g;
      b = custom_b;
    } else {
      // --- PREDEFINED PALETTE (Gradient Pulse) ---
      // Map the physical LED position to draw the full palette across the strip
      uint8_t palette_index = (i * 255) / ctx->num_leds;

      // Shift the gradient slightly forward on every pulse heartbeat!
      int shift_amount = ctx->active_fx_params.direction ? -30 : 30;
      palette_index = (palette_index + (cycle * shift_amount)) % 256;

      get_palette_color(ctx, palette_index, &r, &g, &b);
    }

    rgb_scale(current_brightness, &r, &g, &b);

    err = led_strip_set_pixel(ctx->strip, i, r, g, b);
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "led_strip set pixel error: %d", err);
    }
  }
}

// generic param 0 is used to define the tail length
void render_spin(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %d", err);
    return;
  }

  uint8_t base = process_global_brightness(ctx);

  int active_colors = ctx->active_fx_params.color_count;
  if (active_colors < 1)
    active_colors = 1;

  // 60Hz Speed Adjustment
  int head_pos = (int)(ctx->anim_phase * 2.0f) % ctx->num_leds;

  // Tail Length (param 0). Default to half strip.
  int tail_length = ctx->active_fx_params.params[0];
  if (tail_length <= 0) {
    tail_length = ctx->num_leds / 2;
  }
  if (tail_length < 2)
    tail_length = 2;
  if (tail_length > ctx->num_leds)
    tail_length = ctx->num_leds;

  int segment_spacing = ctx->num_leds / active_colors;

  for (int i = 0; i < ctx->num_leds; i++) {
    int physical_idx =
        ctx->active_fx_params.direction ? (ctx->num_leds - 1 - i) : i;

    uint8_t final_r = 0, final_g = 0, final_b = 0;
    int max_pixel_base = 0;

    for (int c = 0; c < active_colors; c++) {
      int local_head_pos = (head_pos + (c * segment_spacing)) % ctx->num_leds;

      int dist = local_head_pos - i;
      if (dist < 0)
        dist += ctx->num_leds;

      if (dist < tail_length) {
        int dim_factor = 255 - ((dist * 255) / tail_length);
        int pixel_base = (base * dim_factor) / 255;

        if (pixel_base > max_pixel_base) {
          max_pixel_base = pixel_base;

          if (ctx->active_fx_params.palette == PALETTE_CUSTOM ||
              ctx->active_fx_params.palette == PALETTE_NONE) {
            get_discrete_color(ctx, c, &final_r, &final_g, &final_b);

          } else {
            uint8_t palette_index = (i * 255) / ctx->num_leds;

            // Spin the palette color mapping slowly over time
            palette_index = (palette_index + (ctx->frame_no / 2)) % 256;

            get_palette_color(ctx, palette_index, &final_r, &final_g, &final_b);
          }
        }
      }
    }

    if (max_pixel_base > 0) {
      rgb_scale(max_pixel_base, &final_r, &final_g, &final_b);
      err = led_strip_set_pixel(ctx->strip, physical_idx, final_r, final_g,
                                final_b);
    } else {
      err = led_strip_set_pixel(ctx->strip, physical_idx, 0, 0, 0);
    }

    if (err != ESP_OK)
      ESP_LOGE(TAG, "led_strip set pixel error: %d", err);
  }
}

// generic param 0 is used to repeat the gradient
// generic param 1 is used for blend sharpness
void render_gradient_spin(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %d", err);
    return;
  }

  uint8_t base = process_global_brightness(ctx);

  // Segments (param 0)
  int segments = ctx->active_fx_params.params[0];
  if (segments <= 0)
    segments = 1;

  // Blend Sharpness (param 1) -> maps to 1.0 (smooth) down to 0.01 (hard cut)
  int sharpness_param = ctx->active_fx_params.params[1];
  if (sharpness_param <= 0 || sharpness_param > 100)
    sharpness_param = 100;
  float blend_width = (float)sharpness_param / 100.0f;

  // Float-based Speed for absolute smoothness at 60Hz
  float offset = fmodf(ctx->anim_phase * 2.0f, (float)ctx->num_leds);

  // We map the physical strip (0 to LED_COUNT) into a normalized "Phase" (0.0
  // to 1.0) based on how many segments are requested.
  float leds_per_segment = (float)ctx->num_leds / (float)segments;

  for (int i = 0; i < ctx->num_leds; i++) {
    int physical_idx =
        ctx->active_fx_params.direction ? (ctx->num_leds - 1 - i) : i;

    // Shift index by offset, then find where we are inside the current segment
    // length
    float shifted_pos = fmodf((float)i + offset, (float)ctx->num_leds);
    float local_pos = fmodf(shifted_pos, leds_per_segment);

    // Normalize local position to 0.0 -> 1.0 within the segment
    float phase = local_pos / leds_per_segment;

    // Apply Sharpness
    float transition_start = (1.0f - blend_width) / 2.0f;
    float transition_end = 1.0f - transition_start;

    float blend_float = 0.0f;
    if (phase <= transition_start) {
      blend_float = 0.0f;
    } else if (phase >= transition_end) {
      blend_float = 1.0f;
    } else {
      blend_float = (phase - transition_start) / blend_width;
    }

    // Convert to 0-255 index for the palette fetcher
    uint8_t palette_index = (uint8_t)(blend_float * 255.0f);

    // Fetch the color!
    uint8_t r, g, b;
    get_palette_color(ctx, palette_index, &r, &g, &b);

    rgb_scale(base, &r, &g, &b);
    err = led_strip_set_pixel(ctx->strip, physical_idx, r, g, b);
    if (err != ESP_OK)
      ESP_LOGE(TAG, "led_strip set pixel error: %d", err);
  }
}

// generic param 0 is used to dim the saturation
// generic param 1 is used to expand the spread
void render_rainbow(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %d", err);
    return;
  }

  uint8_t base = process_global_brightness(ctx);

  uint16_t raw_desat = ctx->active_fx_params.params[0];
  if (raw_desat > 255) {
    raw_desat = 255;
  }
  const uint8_t saturation = 255 - (uint8_t)raw_desat;

  uint16_t total_spread = ctx->active_fx_params.params[1];
  if (total_spread == 0) {
    total_spread = 360;
  }

  float hue_step = (float)total_spread / (float)ctx->num_leds;
  uint32_t base_hue = (uint32_t)(ctx->anim_phase * 50.0f) % 360;

  for (int i = 0; i < ctx->num_leds; i++) {
    int physical_idx =
        ctx->active_fx_params.direction ? (ctx->num_leds - 1 - i) : i;
    uint16_t hue = (base_hue + (uint16_t)(i * hue_step)) % 360;

    uint8_t r, g, b;
    hsv_to_rgb(hue, saturation, (uint8_t)base, &r, &g, &b);

    err = led_strip_set_pixel(ctx->strip, physical_idx, r, g, b);
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "led_strip set pixel error: %d", err);
    }
  }
}

// generic param 0 is used to space the leds
// generic param 1 is used to count the leds
void render_chase(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %d", err);
    return;
  }

  uint8_t base = process_global_brightness(ctx);

  int active_colors = ctx->active_fx_params.color_count;
  if (active_colors < 1)
    active_colors = 1;

  int spacing = ctx->active_fx_params.params[0];
  if (spacing <= 0)
    spacing = 3; // Default classic spacing

  int width = ctx->active_fx_params.params[1];
  if (width <= 0)
    width = 1; // Default 1 LED lit
  if (width > spacing)
    width = spacing; // Prevent overlapping

  int step = (int)(ctx->anim_phase * 1.5f);
  int offset = step % spacing;

  for (int i = 0; i < ctx->num_leds; i++) {
    int physical_idx =
        ctx->active_fx_params.direction ? (ctx->num_leds - 1 - i) : i;

    int shifted_i = (i - offset) % spacing;
    if (shifted_i < 0)
      shifted_i += spacing;

    // If the shifted index falls within our 'width', this LED is ON
    if (shifted_i < width) {
      uint8_t r, g, b;

      if (ctx->active_fx_params.palette == PALETTE_CUSTOM ||
          ctx->active_fx_params.palette == PALETTE_NONE) {
        // --- CUSTOM PALETTE (Discrete slots) ---
        // block number counted from the moving start (step), floored, so a
        // block keeps its color while it moves (offset-based index changed
        // every block's color each time it moved `spacing` LEDs)
        int d = i - step;
        int block_index =
            (d >= 0) ? (d / spacing) : -((-d + spacing - 1) / spacing);
        int color_idx = ((block_index % active_colors) + active_colors) %
                        active_colors;
        get_discrete_color(ctx, color_idx, &r, &g, &b);
      } else {
        // --- PREDEFINED PALETTE (Spatial Gradient) ---
        uint8_t palette_index = (i * 255) / ctx->num_leds;

        palette_index = (palette_index + (step * 8)) % 256;

        get_palette_color(ctx, palette_index, &r, &g, &b);
      }

      rgb_scale(base, &r, &g, &b);
      err = led_strip_set_pixel(ctx->strip, physical_idx, r, g, b);
    } else {
      // LED is OFF
      err = led_strip_set_pixel(ctx->strip, physical_idx, 0, 0, 0);
    }

    if (err != ESP_OK) {
      ESP_LOGE(TAG, "led_strip set pixel error: %d", err);
    }
  }
}

// generic param 0 is used for the mode
// generic param 1 is used for Fade Head Length
void render_wipe(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK)
    return;

  uint8_t base = process_global_brightness(ctx);
  int active_colors = ctx->active_fx_params.color_count;
  if (active_colors < 1)
    active_colors = 1;

  bool clear_mode = (ctx->active_fx_params.params[0] == 1);
  int fade_len = ctx->active_fx_params.params[1];
  if (fade_len < 0)
    fade_len = 0;

  int total_led_steps = (int)(ctx->anim_phase * 1.5f);
  int phase_multiplier = clear_mode ? 2 : 1;
  int current_phase = (total_led_steps / ctx->num_leds);
  int wipe_progress = total_led_steps % ctx->num_leds;

  int color_cycle = (current_phase / phase_multiplier) % active_colors;
  int prev_cycle = (color_cycle - 1 + active_colors) % active_colors;

  bool wiping_black = clear_mode && (current_phase % 2 != 0);
  bool single_color_overwrite = (!clear_mode && active_colors == 1);

  for (int i = 0; i < ctx->num_leds; i++) {
    int physical_idx =
        ctx->active_fx_params.direction ? (ctx->num_leds - 1 - i) : i;

    uint8_t cur_r = 0, cur_g = 0, cur_b = 0;
    uint8_t bg_r = 0, bg_g = 0, bg_b = 0;

    // Fetch the two states (Current vs Background)
    if (ctx->active_fx_params.palette == PALETTE_CUSTOM ||
        ctx->active_fx_params.palette == PALETTE_NONE) {
      // --- CUSTOM PALETTE ---
      if (!wiping_black)
        get_discrete_color(ctx, color_cycle, &cur_r, &cur_g, &cur_b);
      if (clear_mode && wiping_black) {
        get_discrete_color(ctx, color_cycle, &bg_r, &bg_g, &bg_b);
      } else if (!clear_mode && !single_color_overwrite) {
        get_discrete_color(ctx, prev_cycle, &bg_r, &bg_g, &bg_b);
      }
    } else {
      // --- PREDEFINED PALETTE ---
      // shift the palette once per color cycle (in clear mode a cycle is a
      // color wipe + a black wipe, so the black wipe keeps the same colors)
      int color_phase = current_phase / phase_multiplier;
      uint8_t palette_index = (i * 255) / ctx->num_leds;
      uint8_t active_pal = (palette_index + (color_phase * 64)) % 256;
      uint8_t bg_pal = (palette_index + ((color_phase - 1) * 64)) % 256;

      if (!wiping_black)
        get_palette_color(ctx, active_pal, &cur_r, &cur_g, &cur_b);
      if (clear_mode && wiping_black) {
        get_palette_color(ctx, active_pal, &bg_r, &bg_g, &bg_b);
      } else if (!clear_mode && !single_color_overwrite) {
        get_palette_color(ctx, bg_pal, &bg_r, &bg_g, &bg_b);
      }
    }

    // Blend logic based on playhead position
    uint8_t final_r, final_g, final_b;

    if (i <= wipe_progress) {
      // We are behind the playhead (Active Wipe zone)
      // Check if we are inside the fade tail
      int dist_to_head = wipe_progress - i;
      if (fade_len > 0 && dist_to_head < fade_len) {
        // Smoothly blend from Background (at the head) to Current (at the tail)
        int blend = (dist_to_head * 255) / fade_len;
        final_r = bg_r + ((cur_r - bg_r) * blend) / 255;
        final_g = bg_g + ((cur_g - bg_g) * blend) / 255;
        final_b = bg_b + ((cur_b - bg_b) * blend) / 255;
      } else {
        // Solid active color
        final_r = cur_r;
        final_g = cur_g;
        final_b = cur_b;
      }
    } else {
      // We are ahead of the playhead (Background zone)
      final_r = bg_r;
      final_g = bg_g;
      final_b = bg_b;
    }

    rgb_scale(base, &final_r, &final_g, &final_b);
    err = led_strip_set_pixel(ctx->strip, physical_idx, final_r, final_g,
                              final_b);
  }
}

// generic param 0 is used to change the duty cycle
// generic param 1 is used to soften the transitions
void render_blink(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK)
    return;

  uint8_t base = process_global_brightness(ctx);
  uint8_t r = ctx->active_fx_params.colors[0].r;
  uint8_t g = ctx->active_fx_params.colors[0].g;
  uint8_t b = ctx->active_fx_params.colors[0].b;

  // Define how long one full blink cycle takes in "phase units"
  // Since anim_phase scales with speed, this naturally speeds up/slows down
  float cycle_len = 20.0f;
  float current_phase = fmodf(ctx->anim_phase, cycle_len);

  // Duty Cycle (Param 0): 0 to 100%
  float duty_cycle = ctx->active_fx_params.params[0] / 100.0f;
  if (duty_cycle <= 0.0f)
    duty_cycle = 0.5f; // 0 = not set
  if (duty_cycle > 1.0f)
    duty_cycle = 1.0f; // 100% used to fall back to 50%
  float turn_off_phase = cycle_len * duty_cycle;

  // Fade Softness (Param 1): Maps 0-100 to a max of 25% of the cycle
  float max_fade = cycle_len * 0.25f;
  float fade_phase = (ctx->active_fx_params.params[1] / 100.0f) * max_fade;
  // fade in + fade out must fit in the on time
  if (fade_phase > turn_off_phase / 2.0f)
    fade_phase = turn_off_phase / 2.0f;

  int current_brightness = 0;

  if (current_phase < turn_off_phase) {
    // --- ON PHASE ---
    if (fade_phase > 0.0f && current_phase < fade_phase) {
      // Fading IN
      current_brightness = (int)(base * (current_phase / fade_phase));
    } else if (fade_phase > 0.0f &&
               current_phase > (turn_off_phase - fade_phase)) {
      // Fading OUT
      current_brightness =
          (int)(base * ((turn_off_phase - current_phase) / fade_phase));
    } else {
      // Fully ON
      current_brightness = base;
    }
  } else {
    // --- OFF PHASE ---
    current_brightness = 0;
  }

  rgb_scale(current_brightness, &r, &g, &b);

  for (int i = 0; i < ctx->num_leds; i++) {
    led_strip_set_pixel(ctx->strip, i, r, g, b);
  }
}

// generic param 0 is used to change the color step size
// generic param 0 is used to change the color step size
void render_breathe(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %d", err);
    return;
  }

  uint8_t base = process_global_brightness(ctx);
  float angle = ctx->anim_phase * 0.05f;

  float time_in_cycle = fmodf(angle, M_PI);
  float sin_val = sinf(time_in_cycle);
  float pulse_val = sin_val * sin_val; // Smooth square pulse

  int cycle = (int)(angle / M_PI);
  uint8_t r = 0, g = 0, b = 0;

  if (ctx->active_fx_params.palette == PALETTE_CUSTOM ||
      ctx->active_fx_params.palette == PALETTE_NONE) {

    int active_colors = ctx->active_fx_params.color_count;
    if (active_colors < 1)
      active_colors = 1;

    // Snaps exactly to Green (0), then Red (1), then Blue (2)
    int current_color = cycle % active_colors;

    // Fetch the exact RGB values you set in your API call
    get_discrete_color(ctx, current_color, &r, &g, &b);

  } else {
    // Built-in palettes (Rainbow, Ocean, etc.) can still use param[0] for
    // blending speed
    int step_size = ctx->active_fx_params.params[0];
    if (step_size <= 0)
      step_size = 30; // Default gradual shift

    uint8_t palette_index = (cycle * step_size) % 256;
    get_palette_color(ctx, palette_index, &r, &g, &b);
  }

  uint8_t current_brightness = (uint8_t)(pulse_val * base);
  rgb_scale(current_brightness, &r, &g, &b);

  for (int i = 0; i < ctx->num_leds; i++) {
    led_strip_set_pixel(ctx->strip, i, r, g, b);
  }
}

// generic param 0 is used for Pulse Width (Tail Length)
// generic param 1 is used for Pulse Mode (0 = Wrap, 1 = Bounce)
// generic param 2 is used for Background Dimness %
// generic param 3 is used for Custom Palette Blending (0 = Discrete, 1 = Smooth
// Gradient)
void render_percent_bar(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %d", err);
    return;
  }

  // round to nearest: k/N of the strip lights exactly k LEDs
  int leds_to_light = (ctx->percent * ctx->num_leds + 127) / 255;
  if (leds_to_light <= 0)
    return;
  if (leds_to_light > ctx->num_leds)
    leds_to_light = ctx->num_leds;

  uint8_t base = process_global_brightness(ctx);
  uint8_t speed = ctx->active_fx_params.speed;

  int active_colors = ctx->active_fx_params.color_count;
  if (active_colors < 1)
    active_colors = 1;

  // --- PARAMETERS ---
  int pulse_width = ctx->active_fx_params.params[0];
  if (pulse_width <= 0)
    pulse_width = 3; // Default 3-pixel tail

  int pulse_mode = ctx->active_fx_params.params[1];

  // "Back Dimness %": 0 = not set (default 60% dimmer, as before), 100 = off.
  // It used to be applied as a brightness, the opposite of the timer bar
  int bg_dim_percent = ctx->active_fx_params.params[2];
  if (bg_dim_percent <= 0 && speed != 0)
    bg_dim_percent = 60;
  if (bg_dim_percent > 100)
    bg_dim_percent = 100;

  int blend_custom = ctx->active_fx_params.params[3];

  // --- CALCULATE ANIMATION PHASE ---
  int pulse_pos = 0;
  if (speed > 0 && leds_to_light > 1) {
    // Map the 0-10000 state directly onto the currently lit LEDs
    float phase_ratio = (float)ctx->bar_phase / 10000.0f;

    if (pulse_mode == 1) {
      // MODE 1: BOUNCE
      // 0.0 to 0.5 moves forward, 0.5 to 1.0 moves backward
      if (phase_ratio <= 0.5f) {
        pulse_pos = (int)((phase_ratio * 2.0f) * (leds_to_light - 1));
      } else {
        pulse_pos = (int)(((1.0f - phase_ratio) * 2.0f) * (leds_to_light - 1));
      }
    } else {
      // MODE 0: WRAP AROUND
      pulse_pos = (int)(phase_ratio * leds_to_light);
    }
  }

  // --- RENDER LOOP ---
  for (int i = 0; i < ctx->num_leds; i++) {
    int physical_idx =
        ctx->active_fx_params.direction ? (ctx->num_leds - 1 - i) : i;

    // Turn off LEDs beyond the progress bar limit
    if (i >= leds_to_light) {
      led_strip_set_pixel(ctx->strip, physical_idx, 0, 0, 0);
      continue;
    }

    uint8_t r = 0, g = 0, b = 0;

    // --- FETCH BASE COLOR ---
    if (ctx->active_fx_params.palette == PALETTE_CUSTOM ||
        ctx->active_fx_params.palette == PALETTE_NONE) {
      if (blend_custom > 0 && active_colors > 1) {
        // SMOOTH BLENDING GRADIENT
        float pos_ratio = (float)i / (float)(ctx->num_leds - 1);
        int section = pos_ratio * (active_colors - 1);
        if (section >= active_colors - 1)
          section = active_colors - 2;

        float section_ratio = (pos_ratio * (active_colors - 1)) - section;

        uint8_t r0, g0, b0, r1, g1, b1;
        get_discrete_color(ctx, section, &r0, &g0, &b0);
        get_discrete_color(ctx, section + 1, &r1, &g1, &b1);

        // in int: (r1 - r0) can be negative, and a negative float cast to
        // uint8_t is undefined (the gradient broke when a channel decreased)
        r = clamp_u8(r0 + (int)(((int)r1 - (int)r0) * section_ratio));
        g = clamp_u8(g0 + (int)(((int)g1 - (int)g0) * section_ratio));
        b = clamp_u8(b0 + (int)(((int)b1 - (int)b0) * section_ratio));
      } else {
        // DISCRETE CHUNKS
        int color_idx = (i * active_colors) / ctx->num_leds;
        get_discrete_color(ctx, color_idx, &r, &g, &b);
      }
    } else {
      // PREDEFINED PALETTE
      uint8_t pos_8bit = (i * 255) / ctx->num_leds;
      get_palette_color(ctx, pos_8bit, &r, &g, &b);
    }

    // --- APPLY PULSE ENVELOPE ---
    float local_bright_multiplier = 1.0f;

    if (speed > 0) {
      int dist = i - pulse_pos;

      // Handle correct wrap-around distance for Mode 0 (Wrap)
      if (pulse_mode == 0) {
        if (dist > leds_to_light / 2)
          dist -= leds_to_light;
        else if (dist < -(leds_to_light / 2))
          dist += leds_to_light;
      }

      if (dist < 0)
        dist = -dist; // Absolute distance

      float bg_multiplier = (100.0f - (float)bg_dim_percent) / 100.0f;

      if (dist <= pulse_width) {
        // Smooth linear fade from 100% (head) down to background dimness (tail
        // end)
        float fade_factor = 1.0f - ((float)dist / (float)pulse_width);
        local_bright_multiplier =
            bg_multiplier + (fade_factor * (1.0f - bg_multiplier));
      } else {
        // Outside the pulse, just show background
        local_bright_multiplier = bg_multiplier;
      }
    }

    // --- COMBINE BRIGHTNESS ---
    uint8_t final_brightness = (uint8_t)(base * local_bright_multiplier);
    rgb_scale(final_brightness, &r, &g, &b);

    led_strip_set_pixel(ctx->strip, physical_idx, r, g, b);
  }
}

void render_solid(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %d", err);
    return;
  }

  uint8_t base = process_global_brightness(ctx);

  uint8_t r = ctx->active_fx_params.colors[0].r;
  uint8_t g = ctx->active_fx_params.colors[0].g;
  uint8_t b = ctx->active_fx_params.colors[0].b;

  rgb_scale(base, &r, &g, &b);

  for (int i = 0; i < ctx->num_leds; i++) {

    err = led_strip_set_pixel(ctx->strip, i, r, g, b);
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "led_strip set pixel error: %d", err);
    }
  }
}

void render_off(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %d", err);
    return;
  }

  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;

  for (int i = 0; i < ctx->num_leds; i++) {

    err = led_strip_set_pixel(ctx->strip, i, r, g, b);
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "led_strip set pixel error: %d", err);
    }
  }
}

// generic param 0: Background Dimness %
// generic param 1: Color Mixing
// generic param 2: Breathing anim enabled
// generic param 3: Comet anim enabled
void render_dual_percent_bar(led_task_ctx_t *ctx) {
  esp_err_t err = led_strip_clear(ctx->strip);
  if (err != ESP_OK)
    return;

  // 1. Arc Limits
  // round to nearest: k/N of the strip lights exactly k LEDs
  int leds_minutes = (ctx->percent * ctx->num_leds + 127) / 255;
  int leds_seconds = (ctx->secondary_percent * ctx->num_leds + 127) / 255;

  if (leds_minutes > ctx->num_leds)
    leds_minutes = ctx->num_leds;
  if (leds_seconds > ctx->num_leds)
    leds_seconds = ctx->num_leds;

  uint8_t base_brightness = process_global_brightness(ctx);
  // Get Base Colors
  uint8_t min_r, min_g, min_b;
  uint8_t sec_r, sec_g, sec_b;
  get_discrete_color(ctx, 0, &min_r, &min_g, &min_b);
  get_discrete_color(ctx, 1, &sec_r, &sec_g, &sec_b);

  // --- PARAMETERS ---
  int dim_percent = ctx->active_fx_params.params[0]; // uint8_t wrapped 256+
  if (dim_percent > 100)
    dim_percent = 100;
  float bg_dim_multiplier =
      (100.0f - dim_percent) / 100.0f; // Dimness multiplier

  bool mix_overwrite =
      (ctx->active_fx_params.params[1] != 0); // 0=Add, 1=Overwrite
  bool enable_breathing = (ctx->active_fx_params.params[2] != 0); // 0=Off, 1=On
  bool enable_comet = (ctx->active_fx_params.params[3] != 0);     // 0=Off, 1=On

  // --- ANIMATION 1: Smooth Breathing (Minutes Bar) ---
  float min_dim_factor = 1.0f;
  if (enable_breathing) {
    // Use bar_phase to keep breathing synced without jumps
    float breath_radians = ((float)ctx->bar_phase / 10000.0f) * (M_PI * 2.0f);
    float breath_val = (sinf(breath_radians) + 1.0f) / 2.0f;
    min_dim_factor = 0.6f + (0.4f * breath_val);
  }
  min_dim_factor *= bg_dim_multiplier;

  // --- ANIMATION 2: Ping-Pong Comet (Seconds Bar) ---
  int comet_pos = 0;
  if (leds_seconds > 1) {
    float phase_ratio = (float)ctx->bar_phase / 10000.0f;

    // Ping Pong Math
    if (phase_ratio <= 0.5f) {
      comet_pos = (int)((phase_ratio * 2.0f) * (leds_seconds - 1));
    } else {
      comet_pos = (int)(((1.0f - phase_ratio) * 2.0f) * (leds_seconds - 1));
    }
  }

  for (int i = 0; i < ctx->num_leds; i++) {
    int physical_idx =
        ctx->active_fx_params.direction ? (ctx->num_leds - 1 - i) : i;

    uint8_t r = 0, g = 0, b = 0;
    bool is_lit = false;

    // A. Draw Minutes Bar (Background)
    if (i < leds_minutes) {
      r = min_r;
      g = min_g;
      b = min_b;
      uint8_t local_bright = (uint8_t)(base_brightness * min_dim_factor);
      rgb_scale(local_bright, &r, &g, &b);
      is_lit = true;
    }

    // B. Draw Seconds Bar (Foreground)
    if (i < leds_seconds) {
      uint8_t cr = sec_r, cg = sec_g, cb = sec_b;
      float sec_bright_multiplier = 1.0f;

      if (enable_comet) {
        int dist = i - comet_pos;
        if (dist < 0)
          dist = -dist; // absolute distance

        sec_bright_multiplier = 0.4f; // Base glow behind comet
        if (dist <= 3) {
          sec_bright_multiplier = 1.0f - (0.20f * dist); // Bright comet center
        }
      }

      rgb_scale((uint8_t)(base_brightness * sec_bright_multiplier), &cr, &cg,
                &cb);

      // --- COLOR MIXING MODE ---
      if (is_lit) {
        if (mix_overwrite) {
          // Overwrite mode
          r = cr;
          g = cg;
          b = cb;
        } else {
          // Additive blend mode
          int mixed_r = r + cr;
          int mixed_g = g + cg;
          int mixed_b = b + cb;

          r = (mixed_r > 255) ? 255 : mixed_r;
          g = (mixed_g > 255) ? 255 : mixed_g;
          b = (mixed_b > 255) ? 255 : mixed_b;
        }
      } else {
        r = cr;
        g = cg;
        b = cb;
        is_lit = true;
      }
    }

    // C. Write pixel to strip
    if (is_lit) {
      led_strip_set_pixel(ctx->strip, physical_idx, r, g, b);
    } else {
      led_strip_set_pixel(ctx->strip, physical_idx, 0, 0, 0);
    }
  }
}
