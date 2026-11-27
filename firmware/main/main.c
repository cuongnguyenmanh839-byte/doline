#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include <stdbool.h>

#include "app.h"
#include "ble_cal.h"
#include "board_config.h"
#include "led.h"
#include "line_sensor.h"
#include "mortor.h"

static const char *TAG = "DOLINE_C3";

enum {
  APP_TASK_PRIORITY = 10,
  LINE_TASK_PRIORITY = 8,
  LED_TASK_PRIORITY = 4,
};

static void app_task(void *parameters) {
  (void)parameters;
  TickType_t last_wake = xTaskGetTickCount();

  while (true) {
    app_process();
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(5));
  }
}

static void line_sensor_task(void *parameters) {
  (void)parameters;
  TickType_t last_wake = xTaskGetTickCount();
  uint8_t log_divider = 0;

  while (true) {
    line_sensor_data_t line;
    esp_err_t ret = line_sensor_read(&line);
    if (ret == ESP_OK) {
      app_set_line_sensor_data(&line);
      if (++log_divider >= 50) {
        ESP_LOGI(
            "LINE_TASK", "LT1:%d/%s LT2:%d/%s LP2:%d/%s LP1:%d/%s",
            line.mattrai_1, line_sensor_color_to_string(line.mattrai_1_color),
            line.mattrai_2, line_sensor_color_to_string(line.mattrai_2_color),
            line.matphai_2, line_sensor_color_to_string(line.matphai_2_color),
            line.matphai_1, line_sensor_color_to_string(line.matphai_1_color));
        log_divider = 0;
      }
    } else {
      ESP_LOGW("LINE_TASK", "Doc mat line that bai: %s", esp_err_to_name(ret));
    }
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(2));
  }
}

static void led_task(void *parameters) {
  (void)parameters;

  while (true) {
    led_ir_set_state(true);
    led_white_set_brightness(0);
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

void app_main(void) {
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
      ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    ret = nvs_flash_init();
  }
  ESP_ERROR_CHECK(ret);

  ret = led_init();
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Khoi tao LED that bai: %s", esp_err_to_name(ret));
    return;
  }

  ret = motor_init();
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Khoi tao motor that bai: %s", esp_err_to_name(ret));
    return;
  }

  app_init();

  ret = line_sensor_init();
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Khoi tao mat line that bai: %s", esp_err_to_name(ret));
    return;
  }

  ret = ble_cal_init();
  if (ret != ESP_OK) {
    ESP_LOGW(TAG, "BLE khoi tao that bai (%s), van chay do line thuong",
             esp_err_to_name(ret));
  }

  if (xTaskCreate(app_task, "app", 2048, NULL, APP_TASK_PRIORITY, NULL) !=
          pdPASS ||
      xTaskCreate(line_sensor_task, "line_sensor", 3072, NULL,
                  LINE_TASK_PRIORITY, NULL) != pdPASS ||
      xTaskCreate(led_task, "led", 2048, NULL, LED_TASK_PRIORITY, NULL) !=
          pdPASS) {
    ESP_LOGE(TAG, "Khong the tao du 3 FreeRTOS task");
    motor_stop();
    return;
  }

  vTaskDelete(NULL);
}
