# ledstripfx

LED effects for WS2812 strips and rings, as an ESP-IDF component. Effects run in
their own FreeRTOS task: the application picks a preset and goes on with its
work. Presets can also be read from and written to JSON.

- 12 effects, 4 built-in palettes, or up to 3 custom colors
- Temporary effects that give the strip back to the previous one when done
- Progress bars, with one value or two

The strip is driven over RMT by
[`espressif/led_strip`](https://components.espressif.com/components/espressif/led_strip).
The API may still change before 1.0.

## Requirements

- ESP-IDF 5.0 or later, as its dependencies require (developed on 6.1)
- `espressif/led_strip` ^3.0.3, fetched by the component manager
- `espressif/cjson`, to be added to the manifest of your project

## Installation

Add it to your project, for example as a submodule:

```sh
git submodule add https://github.com/Pierre-Mollard/esp32-ledstripfx-lib components/ledstripfx
```

In `main/idf_component.yml`:

```yaml
dependencies:
  espressif/cjson: "*"
```

In `main/CMakeLists.txt`, with the name of the component's folder:

```cmake
idf_component_register(SRCS "main.c" REQUIRES ledstripfx)
```

## Usage

```c
#include "esp_err.h"
#include "ledstripfx.h"
#include "ledstripfx_types.h"

void app_main(void) {
  ledstripfx_config_t config = {
      .data_pin = GPIO_NUM_13,
      .num_leds = 24,
      .brightness = 125, // 0 to 255
  };
  ESP_ERROR_CHECK(ledstripfx_init(&config));

  effect_preset_t fx = {
      .type = EFFECT_SPIN,
      .speed = 44,
      .intensity = 255,
      .palette = PALETTE_CUSTOM,
      .color_count = 2,
      .colors = {{0, 255, 0}, {0, 0, 255}},
      .params = {8}, // tail length
  };
  ledstripfx_set_effect(fx);
}
```

Call `ledstripfx_init` once, before anything else. If it returns an error,
nothing is left allocated and it can be called again.

`.frame_period_ms` sets the time between two frames, 16 ms by default. It only
changes how smooth the effects are, not their speed. It is rounded down to whole
FreeRTOS ticks, 1 at least: with the default 100 Hz tick, 16 gives 10 ms (100
fps) and 20 gives 50 fps. A frame also can't be shorter than the time to send
it, about 30 µs per LED.

| Function | Use |
| --- | --- |
| `ledstripfx_set_effect(fx)` | Change the effect. During a temporary effect, the new one starts after it |
| `ledstripfx_set_effect_with_duration(fx, ms)` | Temporary effect, 65535 ms at most |
| `ledstripfx_set_brightness(b)` | Global brightness, 0.0 to 1.0, on a non-linear curve |
| `ledstripfx_set_percent(p)` | Value of the `percent` effect, 0.0 to 1.0 |
| `ledstripfx_set_dual_percent(p1, p2)` | Values of the `timer` effect, 0.0 to 1.0 |
| `ledstripfx_parse_effect_preset(item, &fx)` | Read a preset from a cJSON object |
| `ledstripfx_emit_effect_preset(root, key, &fx)` | Add a preset to a cJSON object |

The `set` functions do not block. They return `false` when the command queue is
full, or without a successful `ledstripfx_init`.

## Presets

| Field | Meaning |
| --- | --- |
| `type` | The effect, see below |
| `speed` | 0 to 255, the same on any tick rate and strip length |
| `intensity` | 0 to 255, multiplied with the global brightness. **0 is black** |
| `direction` | 0 is forward, anything else reversed |
| `palette` | `none`, `custom`, `rainbow`, `heat`, `ocean` or `french`. The first two use `colors` |
| `color_count` | Number of colors in use, 3 at most |
| `colors` | The colors |
| `params` | 4 values whose meaning depends on the effect |

### Effects

A parameter left at 0 takes the default, where one is given.

| JSON name | C name | `params[0]` | `params[1]` | `params[2]` | `params[3]` |
| --- | --- | --- | --- | --- | --- |
| `off` | `EFFECT_OFF` | | | | |
| `solid` | `EFFECT_SOLID` | | | | |
| `rainbow` | `EFFECT_RAINBOW` | Desaturation, 0-255 | Hue spread in degrees (360) | | |
| `breathe` | `EFFECT_BREATHE` | Palette step per breath (30) | | | |
| `blink` | `EFFECT_BLINK` | Duty cycle % (50) | Fade softness, 0-100 | | |
| `color_wipe` | `EFFECT_COLOR_WIPE` | 1: wipe to black between colors | Fade length in LEDs | | |
| `chase` | `EFFECT_CHASE` | Spacing in LEDs (3) | Lit LEDs per block (1) | | |
| `spin` | `EFFECT_SPIN` | Tail length in LEDs (half the strip) | | | |
| `pulse` | `EFFECT_PULSE` | Sharpness, 1-4 (1) | | | |
| `gradient_spin` | `EFFECT_GRADIENT_SPIN` | Gradient repeats (1) | Blend width %, low is a hard cut (100) | | |
| `percent` | `EFFECT_PERCENT` | Pulse width in LEDs (3) | 0: wrap, 1: bounce | Background dimness % (60) | 1: blend custom colors |
| `timer` | `EFFECT_DUAL_PERCENT` | First bar dimness % | 0: add colors, 1: overwrite | 1: first bar breathes | 1: comet on second bar |

`solid` and `blink` always use the first color, and `rainbow` ignores both
palette and colors.

### JSON

```json
{
  "type": "spin",
  "speed": 44,
  "intensity": 255,
  "direction": 0,
  "palette": "custom",
  "colors": ["#00FF00", "#0000FF"],
  "params": [8, 0, 0, 0]
}
```

Missing fields are read as 0 (`type` as `solid`, `palette` as `none`), so always
give an `intensity`. `color_count` is optional and defaults to the number of
colors.

## Test app

```sh
cd test_app
idf.py set-target esp32
idf.py flash monitor
```

Or, with [maxicom](https://github.com/Pierre-Mollard/maxicom) already running for the logs:

```sh
source test_app/setup_env.sh  # bash or zsh
fastbuild                     # build, flash, reset, logs in maxicom
```

`flashlog` only flashes, `fullbuild` cleans first. Set `IDF_PATH` if ESP-IDF is
not in `~/cots/esp-idf`, and `ESPPORT` if the board is not on `/dev/ttyUSB0`.

It shows every effect in a loop and logs the name of the current one. It expects
24 LEDs on GPIO 13. Keep the repository's folder named `esp32-ledstripfx-lib`:
the test app looks the component up by that name.

## License

Licensed under either of [Apache License, Version 2.0](LICENSE-APACHE) or
[MIT license](LICENSE-MIT) at your option.

Unless you explicitly state otherwise, any contribution intentionally submitted
for inclusion in ledstripfx by you, as defined in the Apache-2.0 license, shall
be dual licensed as above, without any additional terms or conditions.
