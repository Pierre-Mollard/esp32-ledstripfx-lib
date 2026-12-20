#include "ledstripfx.h"
#include "esp_err.h"
#include "esp_log.h"
#include "led_strip.h"
#include "ledstripfx_internal.h"
#include <stdint.h>

static const char *TAG = "led-strip";

esp_err_t ledstripfx_init(const ledstripfx_config_t *config) {
  // num_leds: the effects divide by it
  if (config == NULL || config->num_leds == 0) {
    ESP_LOGE(TAG, "invalid config");
    return ESP_ERR_INVALID_ARG;
  }
  if (led_strip_task_is_started()) {
    ESP_LOGE(TAG, "already initialized");
    return ESP_ERR_INVALID_STATE;
  }

  led_strip_config_t strip_config = {.strip_gpio_num = config->data_pin,
                                     .max_leds = config->num_leds,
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

  led_strip_handle_t strip = NULL;
  esp_err_t err = led_strip_new_rmt_device(&strip_config, &rmt_config, &strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip new rmt error: %s", esp_err_to_name(err));
    return err;
  }

  // From here on, an error must also free the strip
  err = led_strip_clear(strip);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "led_strip clear error: %s", esp_err_to_name(err));
    goto fail;
  }

  err = led_strip_init_task(strip, config);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "task start error: %s", esp_err_to_name(err));
    goto fail;
  }
  return ESP_OK;

fail:
  led_strip_del(strip);
  return err;
}
