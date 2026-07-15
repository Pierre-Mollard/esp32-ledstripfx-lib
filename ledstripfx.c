#include "ledstripfx.h"
#include "esp_err.h"
#include "esp_log.h"
#include "led_strip.h"
#include "ledstripfx_internal.h"
#include <stdint.h>

static led_strip_handle_t strip;
static const char *TAG = "led-strip";

void ledstripfx_init(gpio_num_t data_pin, uint8_t init_brightness,
                     uint16_t num_leds) {
  led_strip_config_t strip_config = {.strip_gpio_num = data_pin,
                                     .max_leds = num_leds,
                                     .led_model = LED_MODEL_WS2812,
                                     .color_component_format =
                                         LED_STRIP_COLOR_COMPONENT_FMT_GRB,
                                     .flags = {
                                         .invert_out = false,
                                     }};

  led_strip_rmt_config_t rmt_config = {.clk_src = RMT_CLK_SRC_DEFAULT,
                                       .resolution_hz = 10 * 1000 * 1000,
                                       .flags = {
                                           .with_dma = false,
                                       }};

  esp_err_t err = led_strip_new_rmt_device(&strip_config, &rmt_config, &strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip new rmt error: %d", err);
  }
  err = led_strip_clear(strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %d", err);
  }

  led_strip_init_task(strip, init_brightness, num_leds);
}
