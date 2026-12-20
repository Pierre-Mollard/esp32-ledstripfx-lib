#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ledstripfx.h"
#include "ledstripfx_types.h"

#define TEST_LED_GPIO GPIO_NUM_13
#define TEST_LED_COUNT 23
#define TEST_BRIGHTNESS 125

#define STEP_MS 100 // how often the bars move

static const char *TAG = "test-app";

#define COLORS_GRB {{0, 255, 0}, {255, 0, 0}, {0, 0, 255}} // green, red, blue

typedef struct {
  const char *name;
  uint32_t duration_ms;
  effect_preset_t fx;
} demo_t;

// Every effect once, in the order of effect_type_t. See the README for params
static const demo_t demos[] = {
    {"off", 2000, {.type = EFFECT_OFF}},
    {"solid",
     3000,
     {.type = EFFECT_SOLID,
      .intensity = 255,
      .color_count = 1,
      .colors = {{0, 255, 0}}}},
    {"rainbow", 6000, {.type = EFFECT_RAINBOW, .speed = 8, .intensity = 255}},
    {"breathe",
     10000,
     {.type = EFFECT_BREATHE,
      .speed = 100,
      .intensity = 255,
      .palette = PALETTE_CUSTOM,
      .color_count = 3,
      .colors = COLORS_GRB}},
    {"blink",
     6000,
     {.type = EFFECT_BLINK,
      .speed = 44,
      .intensity = 255,
      .color_count = 1,
      .colors = {{255, 0, 0}}}},
    {"color_wipe",
     8000,
     {.type = EFFECT_COLOR_WIPE,
      .speed = 44,
      .intensity = 255,
      .palette = PALETTE_CUSTOM,
      .color_count = 3,
      .colors = COLORS_GRB}},
    {"chase",
     6000,
     {.type = EFFECT_CHASE,
      .speed = 15,
      .intensity = 255,
      .palette = PALETTE_CUSTOM,
      .color_count = 3,
      .colors = COLORS_GRB}},
    {"spin",
     6000,
     {.type = EFFECT_SPIN,
      .speed = 44,
      .intensity = 255,
      .direction = 1,
      .palette = PALETTE_CUSTOM,
      .color_count = 3,
      .colors = COLORS_GRB,
      .params = {8}}}, // tail length
    {"pulse",
     8000,
     {.type = EFFECT_PULSE,
      .speed = 44,
      .intensity = 255,
      .palette = PALETTE_CUSTOM,
      .color_count = 3,
      .colors = COLORS_GRB}},
    {"gradient_spin",
     6000,
     {.type = EFFECT_GRADIENT_SPIN,
      .speed = 20,
      .intensity = 255,
      .palette = PALETTE_OCEAN}},
    {"percent",
     10000,
     {.type = EFFECT_PERCENT,
      .speed = 100,
      .intensity = 255,
      .palette = PALETTE_HEAT}},
    {"timer (dual percent)",
     10000,
     {.type = EFFECT_DUAL_PERCENT,
      .speed = 100,
      .intensity = 255,
      .palette = PALETTE_CUSTOM,
      .color_count = 2,
      .colors = {{0, 0, 255}, {255, 0, 0}},
      .params = {50, 0, 0, 1}}}, // first bar dimmed, comet on the second
};

#define DEMO_COUNT (sizeof(demos) / sizeof(demos[0]))

// Wait for the end of the demo. The bars go from 0 to 100 % meanwhile, the
// second one of the timer 4 times faster
static void run_demo(const demo_t *demo) {
  for (uint32_t t = 0; t < demo->duration_ms; t += STEP_MS) {
    float progress = (float)t / (float)(demo->duration_ms - STEP_MS);

    if (demo->fx.type == EFFECT_PERCENT) {
      ledstripfx_set_percent(progress);
    } else if (demo->fx.type == EFFECT_DUAL_PERCENT) {
      float fast = progress * 4.0f;
      ledstripfx_set_dual_percent(progress, fast - (int)fast);
    }
    vTaskDelay(pdMS_TO_TICKS(STEP_MS));
  }
}

void app_main(void) {
  const ledstripfx_config_t config = {
      .data_pin = TEST_LED_GPIO,
      .num_leds = TEST_LED_COUNT,
      .brightness = TEST_BRIGHTNESS,
  };
  ESP_ERROR_CHECK(ledstripfx_init(&config));

  while (true) {
    for (size_t i = 0; i < DEMO_COUNT; i++) {
      const demo_t *demo = &demos[i];
      ESP_LOGI(TAG, "[%u/%u] %s, %u s", (unsigned)(i + 1), (unsigned)DEMO_COUNT,
               demo->name, (unsigned)(demo->duration_ms / 1000));

      if (!ledstripfx_set_effect(demo->fx)) {
        ESP_LOGE(TAG, "%s not set: command queue full", demo->name);
      }
      run_demo(demo);
    }
  }
}
