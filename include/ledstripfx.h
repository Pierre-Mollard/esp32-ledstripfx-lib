#pragma once

#include "esp_err.h"
#include "soc/gpio_num.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TASK_LEDSTRIP_STACK_DEPTH 4096
#define TASK_LEDSTRIP_PRIORITY 3
#define TASK_LEDSTRIP_QUEUE_SIZE 12

#define LEDSTRIP_REFRESH_RATE_MS 16 // default of frame_period_ms

typedef struct {
  gpio_num_t data_pin;
  uint16_t num_leds;        // at least 1
  uint8_t brightness;       // 0 to 255, left out is 0: black
  uint16_t frame_period_ms; // 0 or left out: LEDSTRIP_REFRESH_RATE_MS. Rounded
                            // down to whole FreeRTOS ticks, 1 at least
} ledstripfx_config_t;

// Call it once, before anything else. After an error nothing is left allocated,
// so it can be called again:
// - ESP_ERR_INVALID_ARG: no config, no LEDs, or a pin that can't be used
// - ESP_ERR_INVALID_STATE: already initialized
// - ESP_ERR_NO_MEM: no memory for the strip, the queue or the task
// - others: from the led_strip and RMT drivers
esp_err_t ledstripfx_init(const ledstripfx_config_t *config);

bool ledstripfx_set_percent(float percent);

bool ledstripfx_set_dual_percent(float percent1, float percent2);

bool ledstripfx_set_brightness(float brightness);

#ifdef __cplusplus
}
#endif
