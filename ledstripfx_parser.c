#include "ledstripfx_types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "cJSON.h"
#include "esp_err.h"

static bool color_equal(const color_t *a, const color_t *b) {
  return a && b && a->r == b->r && a->g == b->g && a->b == b->b;
}

bool ledstripfx_effect_preset_equal(const effect_preset_t *a,
                                    const effect_preset_t *b) {
  if (!a || !b)
    return false;

  if (a->type != b->type || a->speed != b->speed ||
      a->intensity != b->intensity || a->direction != b->direction ||
      a->color_count != b->color_count || a->palette != b->palette) {
    return false;
  }

  for (size_t i = 0; i < EFFECT_MAX_COLORS; ++i) {
    if (!color_equal(&a->colors[i], &b->colors[i])) {
      return false;
    }
  }

  for (size_t i = 0; i < EFFECT_MAX_PARAMS; ++i) {
    if (a->params[i] != b->params[i]) {
      return false;
    }
  }

  return true;
}

static uint8_t clamp_u8_int(int value) {
  if (value < 0)
    return 0;
  if (value > 255)
    return 255;
  return (uint8_t)value;
}

static uint16_t clamp_u16_int(int value) {
  if (value < 0)
    return 0;
  if (value > 65535)
    return 65535;
  return (uint16_t)value;
}

static const char *effect_type_to_string(effect_type_t type) {
  switch (type) {
  case EFFECT_SOLID:
    return "solid";
  case EFFECT_RAINBOW:
    return "rainbow";
  case EFFECT_BREATHE:
    return "breathe";
  case EFFECT_BLINK:
    return "blink";
  case EFFECT_COLOR_WIPE:
    return "color_wipe";
  case EFFECT_CHASE:
    return "chase";
  case EFFECT_SPIN:
    return "spin";
  case EFFECT_PULSE:
    return "pulse";
  case EFFECT_GRADIENT_SPIN:
    return "gradient_spin";
  case EFFECT_OFF:
    return "off";
  case EFFECT_PERCENT:
    return "percent";
  case EFFECT_DUAL_PERCENT:
    return "timer";
  default:
    return "solid";
  }
}

static bool effect_type_from_string(const char *s, effect_type_t *out) {
  if (!s || !out)
    return false;

  if (strcmp(s, "solid") == 0)
    *out = EFFECT_SOLID;
  else if (strcmp(s, "rainbow") == 0)
    *out = EFFECT_RAINBOW;
  else if (strcmp(s, "breathe") == 0)
    *out = EFFECT_BREATHE;
  else if (strcmp(s, "blink") == 0)
    *out = EFFECT_BLINK;
  else if (strcmp(s, "color_wipe") == 0)
    *out = EFFECT_COLOR_WIPE;
  else if (strcmp(s, "chase") == 0)
    *out = EFFECT_CHASE;
  else if (strcmp(s, "spin") == 0)
    *out = EFFECT_SPIN;
  else if (strcmp(s, "pulse") == 0)
    *out = EFFECT_PULSE;
  else if (strcmp(s, "gradient_spin") == 0)
    *out = EFFECT_GRADIENT_SPIN;
  else if (strcmp(s, "off") == 0)
    *out = EFFECT_OFF;
  else if (strcmp(s, "percent") == 0)
    *out = EFFECT_PERCENT;
  else if (strcmp(s, "timer") == 0)
    *out = EFFECT_DUAL_PERCENT;
  else
    return false;

  return true;
}

static const char *palette_type_to_string(palette_type_t type) {
  switch (type) {
  case PALETTE_NONE:
    return "none";
  case PALETTE_RAINBOW:
    return "rainbow";
  case PALETTE_HEAT:
    return "heat";
  case PALETTE_OCEAN:
    return "ocean";
  case PALETTE_FRENCH:
    return "french";
  case PALETTE_CUSTOM:
    return "custom";
  default:
    return "none";
  }
}

static bool palette_type_from_string(const char *s, palette_type_t *out) {
  if (!s || !out)
    return false;

  if (strcmp(s, "none") == 0)
    *out = PALETTE_NONE;
  else if (strcmp(s, "rainbow") == 0)
    *out = PALETTE_RAINBOW;
  else if (strcmp(s, "heat") == 0)
    *out = PALETTE_HEAT;
  else if (strcmp(s, "ocean") == 0)
    *out = PALETTE_OCEAN;
  else if (strcmp(s, "custom") == 0)
    *out = PALETTE_CUSTOM;
  else if (strcmp(s, "french") == 0)
    *out = PALETTE_FRENCH;
  else
    return false;

  return true;
}

static bool hex_nibble(char c, uint8_t *out) {
  if (c >= '0' && c <= '9') {
    *out = (uint8_t)(c - '0');
    return true;
  }
  if (c >= 'a' && c <= 'f') {
    *out = (uint8_t)(10 + c - 'a');
    return true;
  }
  if (c >= 'A' && c <= 'F') {
    *out = (uint8_t)(10 + c - 'A');
    return true;
  }
  return false;
}

static esp_err_t parse_hex_color_string(const char *s, color_t *out) {
  if (!s || !out)
    return ESP_ERR_INVALID_ARG;
  if (strlen(s) != 7 || s[0] != '#')
    return ESP_ERR_INVALID_ARG;

  uint8_t n[6];
  for (int i = 0; i < 6; ++i) {
    if (!hex_nibble(s[i + 1], &n[i]))
      return ESP_ERR_INVALID_ARG;
  }

  out->r = (uint8_t)((n[0] << 4) | n[1]);
  out->g = (uint8_t)((n[2] << 4) | n[3]);
  out->b = (uint8_t)((n[4] << 4) | n[5]);
  return ESP_OK;
}

static void emit_hex_color_string(const color_t *c, char out[8]) {
  snprintf(out, 8, "#%02X%02X%02X", c->r, c->g, c->b);
}

esp_err_t ledstripfx_parse_effect_preset(cJSON *item, effect_preset_t *out) {
  if (!cJSON_IsObject(item) || !out) {
    return ESP_ERR_INVALID_ARG;
  }

  effect_preset_t parsed = {0};
  parsed.type = EFFECT_SOLID;
  parsed.palette = PALETTE_NONE;

  cJSON *type = cJSON_GetObjectItemCaseSensitive(item, "type");
  if (type) {
    if (!cJSON_IsString(type) ||
        !effect_type_from_string(type->valuestring, &parsed.type)) {
      return ESP_ERR_INVALID_ARG;
    }
  }

  cJSON *speed = cJSON_GetObjectItemCaseSensitive(item, "speed");
  if (speed) {
    if (!cJSON_IsNumber(speed))
      return ESP_ERR_INVALID_ARG;
    parsed.speed = clamp_u8_int(speed->valueint);
  }

  cJSON *intensity = cJSON_GetObjectItemCaseSensitive(item, "intensity");
  if (intensity) {
    if (!cJSON_IsNumber(intensity))
      return ESP_ERR_INVALID_ARG;
    parsed.intensity = clamp_u8_int(intensity->valueint);
  }

  cJSON *direction = cJSON_GetObjectItemCaseSensitive(item, "direction");
  if (direction) {
    if (!cJSON_IsNumber(direction))
      return ESP_ERR_INVALID_ARG;
    parsed.direction = clamp_u8_int(direction->valueint);
  }

  cJSON *palette = cJSON_GetObjectItemCaseSensitive(item, "palette");
  if (palette) {
    if (!cJSON_IsString(palette) ||
        !palette_type_from_string(palette->valuestring, &parsed.palette)) {
      return ESP_ERR_INVALID_ARG;
    }
  }

  cJSON *color_count_item =
      cJSON_GetObjectItemCaseSensitive(item, "color_count");
  if (color_count_item && cJSON_IsNumber(color_count_item)) {
    parsed.color_count = clamp_u8_int(color_count_item->valueint);
    // effects index colors[] up to color_count - 1: never past the array,
    // even when no "colors" array is sent to clamp it below
    if (parsed.color_count > EFFECT_MAX_COLORS)
      parsed.color_count = EFFECT_MAX_COLORS;
  }

  cJSON *colors = cJSON_GetObjectItemCaseSensitive(item, "colors");
  if (colors) {
    if (!cJSON_IsArray(colors))
      return ESP_ERR_INVALID_ARG;

    int array_size = cJSON_GetArraySize(colors);
    if (array_size < 0 || array_size > EFFECT_MAX_COLORS)
      return ESP_ERR_INVALID_ARG;

    // If color_count wasn't explicitly provided, fall back to the array size
    if (parsed.color_count == 0) {
      parsed.color_count = (uint8_t)array_size;
    }
    // Ensure color_count doesn't exceed the number of colors actually provided
    else if (parsed.color_count > array_size) {
      parsed.color_count = (uint8_t)array_size;
    }

    // Always parse the colors up to the requested count
    for (int i = 0; i < parsed.color_count; ++i) {
      cJSON *entry = cJSON_GetArrayItem(colors, i);
      if (!cJSON_IsString(entry))
        return ESP_ERR_INVALID_ARG;

      esp_err_t err =
          parse_hex_color_string(entry->valuestring, &parsed.colors[i]);
      if (err != ESP_OK)
        return err;
    }
  }

  cJSON *params = cJSON_GetObjectItemCaseSensitive(item, "params");
  if (params) {
    if (!cJSON_IsArray(params))
      return ESP_ERR_INVALID_ARG;

    int count = cJSON_GetArraySize(params);
    if (count < 0 || count > EFFECT_MAX_PARAMS)
      return ESP_ERR_INVALID_ARG;

    for (int i = 0; i < count; ++i) {
      cJSON *entry = cJSON_GetArrayItem(params, i);
      if (!cJSON_IsNumber(entry))
        return ESP_ERR_INVALID_ARG;
      parsed.params[i] = clamp_u16_int(entry->valueint);
    }
  }

  *out = parsed;
  return ESP_OK;
}

esp_err_t ledstripfx_emit_effect_preset(cJSON *root, const char *key,
                                        const effect_preset_t *fx) {
  if (!root || !key || !fx) {
    return ESP_ERR_INVALID_ARG;
  }

  cJSON *obj = cJSON_CreateObject();
  if (!obj)
    return ESP_ERR_NO_MEM;

  cJSON_AddStringToObject(obj, "type", effect_type_to_string(fx->type));
  cJSON_AddNumberToObject(obj, "speed", fx->speed);
  cJSON_AddNumberToObject(obj, "intensity", fx->intensity);
  cJSON_AddNumberToObject(obj, "direction", fx->direction);
  cJSON_AddStringToObject(obj, "palette", palette_type_to_string(fx->palette));

  cJSON *colors = cJSON_CreateArray();
  if (!colors) {
    cJSON_Delete(obj);
    return ESP_ERR_NO_MEM;
  }

  for (uint8_t i = 0; i < fx->color_count && i < EFFECT_MAX_COLORS; ++i) {
    char hex[8];
    emit_hex_color_string(&fx->colors[i], hex);
    cJSON_AddItemToArray(colors, cJSON_CreateString(hex));
  }
  cJSON_AddItemToObject(obj, "colors", colors);

  cJSON *params = cJSON_CreateArray();
  if (!params) {
    cJSON_Delete(obj);
    return ESP_ERR_NO_MEM;
  }

  for (size_t i = 0; i < EFFECT_MAX_PARAMS; ++i) {
    cJSON_AddItemToArray(params, cJSON_CreateNumber(fx->params[i]));
  }
  cJSON_AddItemToObject(obj, "params", params);

  cJSON_AddItemToObject(root, key, obj);
  return ESP_OK;
}
