#pragma once

#include "soc/gpio_num.h"
#include <stdint.h>

#define TASK_LEDSTRIP_STACK_DEPTH 4096
#define TASK_LEDSTRIP_PRIORITY 3
#define TASK_LEDSTRIP_QUEUE_SIZE 12

#define LEDSTRIP_REFRESH_RATE_MS 16

void ledstripfx_init(gpio_num_t data_pin, uint8_t init_brightness,
                     uint16_t num_leds);

bool ledstripfx_set_percent(float percent);

bool ledstripfx_set_dual_percent(float percent1, float percent2);

bool ledstripfx_set_brightness(float brightness);

bool ledstripfx_set_color(uint32_t color);
