#include "ledstripfx.h"
#include "ledstripfx_types.h"
#include <stdio.h>

void app_main(void) {
  printf("Test app running\n");

  ledstripfx_init(13, 125, 24);

  effect_preset_t success_fx = {0};

  success_fx.type = EFFECT_SPIN;
  success_fx.palette = PALETTE_CUSTOM;
  success_fx.speed = 44;
  success_fx.intensity = 255;
  success_fx.direction = 1;
  success_fx.color_count = 3;
  success_fx.colors[0].r = 0;
  success_fx.colors[0].g = 255;
  success_fx.colors[0].b = 0;
  success_fx.colors[1].r = 255;
  success_fx.colors[1].g = 0;
  success_fx.colors[1].b = 0;
  success_fx.colors[2].r = 0;
  success_fx.colors[2].g = 0;
  success_fx.colors[2].b = 255;
  success_fx.params[0] = 8;

  ledstripfx_set_effect(success_fx);

  success_fx.type = EFFECT_BREATHE;
  success_fx.palette = PALETTE_CUSTOM;
  success_fx.speed = 44;
  success_fx.intensity = 255;
  success_fx.direction = 1;
  success_fx.color_count = 3;
  success_fx.colors[0].r = 0;
  success_fx.colors[0].g = 255;
  success_fx.colors[0].b = 0;
  success_fx.colors[1].r = 255;
  success_fx.colors[1].g = 0;
  success_fx.colors[1].b = 0;
  success_fx.colors[2].r = 0;
  success_fx.colors[2].g = 0;
  success_fx.colors[2].b = 255;
  success_fx.params[0] = 8;

  ledstripfx_set_effect(success_fx);
}
