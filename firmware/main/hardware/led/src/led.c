#include "led.h"
#include "board_config.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"

static const char *TAG = "LED_DRIVER";

#define LED_WHITE_MODE LEDC_LOW_SPEED_MODE
#define LED_WHITE_TIMER LEDC_TIMER_0
#define LED_WHITE_CHANNEL LEDC_CHANNEL_0
#define LED_WHITE_DUTY_RES LEDC_TIMER_8_BIT
#define LED_WHITE_FREQ_HZ 5000

static bool s_white_led_state = false;
static uint8_t s_white_led_brightness = 0;
static bool s_ir_led_state = false;
static bool s_onboard_led_state = false;

esp_err_t led_init(void) {
  ESP_LOGI(TAG, "Khoi tao he thong den LED...");

  ledc_timer_config_t ledc_timer = {.speed_mode = LED_WHITE_MODE,
                                    .timer_num = LED_WHITE_TIMER,
                                    .duty_resolution = LED_WHITE_DUTY_RES,
                                    .freq_hz = LED_WHITE_FREQ_HZ,
                                    .clk_cfg = LEDC_AUTO_CLK};
  esp_err_t ret = ledc_timer_config(&ledc_timer);
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Loi cau hinh LEDC Timer cho White LED: %s",
             esp_err_to_name(ret));
    return ret;
  }

  ledc_channel_config_t ledc_channel = {.speed_mode = LED_WHITE_MODE,
                                        .channel = LED_WHITE_CHANNEL,
                                        .timer_sel = LED_WHITE_TIMER,
                                        .intr_type = LEDC_INTR_DISABLE,
                                        .gpio_num = W_LED_PIN,
                                        .duty = 0,
                                        .hpoint = 0};
  ret = ledc_channel_config(&ledc_channel);
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Loi cau hinh LEDC Channel cho White LED: %s",
             esp_err_to_name(ret));
    return ret;
  }

  gpio_config_t io_conf = {.pin_bit_mask = (1ULL << IR_LED_PIN),
                           .mode = GPIO_MODE_OUTPUT,
                           .pull_up_en = GPIO_PULLUP_DISABLE,
                           .pull_down_en = GPIO_PULLDOWN_ENABLE,
                           .intr_type = GPIO_INTR_DISABLE};
  ret = gpio_config(&io_conf);
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Loi cau hinh GPIO cho IR LED: %s", esp_err_to_name(ret));
    return ret;
  }

  led_ir_set_state(false);
  led_white_set_brightness(0);

  ESP_LOGI(
      TAG,
      "He thong LED khoi tao thanh cong! (W_LED: GPIO %d, IR_LED: GPIO %d)",
      W_LED_PIN, IR_LED_PIN);
  return ESP_OK;
}

esp_err_t led_white_set_brightness(uint8_t brightness_percent) {
  if (brightness_percent > 100) {
    brightness_percent = 100;
  }
  s_white_led_brightness = brightness_percent;
  s_white_led_state = (brightness_percent > 0);

  uint32_t duty = (brightness_percent * 255) / 100;

  esp_err_t ret = ledc_set_duty(LED_WHITE_MODE, LED_WHITE_CHANNEL, duty);
  if (ret == ESP_OK) {
    ret = ledc_update_duty(LED_WHITE_MODE, LED_WHITE_CHANNEL);
  }
  return ret;
}

esp_err_t led_white_set_state(bool on) {
  return led_white_set_brightness(on ? 10 : 0);
}

esp_err_t led_ir_set_state(bool on) {
  s_ir_led_state = on;
  return gpio_set_level(IR_LED_PIN, on ? 1 : 0);
}

esp_err_t led_ir_toggle(void) { return led_ir_set_state(!s_ir_led_state); }

esp_err_t led_onboard_set_state(bool on) {
  s_onboard_led_state = on;

  return gpio_set_level(ONBOARD_LED_PIN, on ? 0 : 1);
}

esp_err_t led_onboard_toggle(void) {
  return led_onboard_set_state(!s_onboard_led_state);
}
