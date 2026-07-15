idf_component_register(SRCS "ledstripfx.c"
                            "ledstripfx_effects.c"
                            "ledstripfx_task.c"
                            "ledstripfx_parser.c"
                            "ledstripfx_internal.h"
                    INCLUDE_DIRS "include"
                    REQUIRES driver cjson
                    PRIV_REQUIRES led_strip esp_timer)

# led_strip is hidden to the user for now since the general context is hidden
# driver for abstraction of hw
# cjson to provides parsers
# esp_timer to get time internal
