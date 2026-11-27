#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t led_init(void);

esp_err_t led_white_set_state(bool on);

esp_err_t led_white_set_brightness(uint8_t brightness_percent);

esp_err_t led_ir_set_state(bool on);

esp_err_t led_ir_toggle(void);

esp_err_t led_onboard_set_state(bool on);

esp_err_t led_onboard_toggle(void);

#ifdef __cplusplus
}
#endif
