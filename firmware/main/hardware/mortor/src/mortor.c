#include "mortor.h"
#include "board_config.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include <stdlib.h>

static const char *TAG = "MOTOR_DRIVER";

#define MOTOR_LEDC_MODE LEDC_LOW_SPEED_MODE
#define MOTOR_LEDC_TIMER LEDC_TIMER_1
#define MOTOR_DUTY_RES LEDC_TIMER_10_BIT
#define MOTOR_MAX_DUTY 1023
#define MOTOR_FREQ_HZ 20000

#define MOTOR_L_A_CHANNEL LEDC_CHANNEL_1
#define MOTOR_L_B_CHANNEL LEDC_CHANNEL_2
#define MOTOR_R_A_CHANNEL LEDC_CHANNEL_3
#define MOTOR_R_B_CHANNEL LEDC_CHANNEL_4

esp_err_t motor_init(void) {
  ESP_LOGI(TAG, "Khoi tao he thong dieu khien dong co DC (LEDC PWM)...");

  ledc_timer_config_t timer_conf = {.speed_mode = MOTOR_LEDC_MODE,
                                    .timer_num = MOTOR_LEDC_TIMER,
                                    .duty_resolution = MOTOR_DUTY_RES,
                                    .freq_hz = MOTOR_FREQ_HZ,
                                    .clk_cfg = LEDC_AUTO_CLK};
  esp_err_t ret = ledc_timer_config(&timer_conf);
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "Loi cau hinh LEDC Timer cho Motor: %s",
             esp_err_to_name(ret));
    return ret;
  }

  ledc_channel_config_t channels[4] = {{.speed_mode = MOTOR_LEDC_MODE,
                                        .channel = MOTOR_L_A_CHANNEL,
                                        .timer_sel = MOTOR_LEDC_TIMER,
                                        .intr_type = LEDC_INTR_DISABLE,
                                        .gpio_num = MOTOR_L_A_PIN,
                                        .duty = 0,
                                        .hpoint = 0},
                                       {.speed_mode = MOTOR_LEDC_MODE,
                                        .channel = MOTOR_L_B_CHANNEL,
                                        .timer_sel = MOTOR_LEDC_TIMER,
                                        .intr_type = LEDC_INTR_DISABLE,
                                        .gpio_num = MOTOR_L_B_PIN,
                                        .duty = 0,
                                        .hpoint = 0},
                                       {.speed_mode = MOTOR_LEDC_MODE,
                                        .channel = MOTOR_R_A_CHANNEL,
                                        .timer_sel = MOTOR_LEDC_TIMER,
                                        .intr_type = LEDC_INTR_DISABLE,
                                        .gpio_num = MOTOR_R_A_PIN,
                                        .duty = 0,
                                        .hpoint = 0},
                                       {.speed_mode = MOTOR_LEDC_MODE,
                                        .channel = MOTOR_R_B_CHANNEL,
                                        .timer_sel = MOTOR_LEDC_TIMER,
                                        .intr_type = LEDC_INTR_DISABLE,
                                        .gpio_num = MOTOR_R_B_PIN,
                                        .duty = 0,
                                        .hpoint = 0}};

  for (int i = 0; i < 4; i++) {
    ret = ledc_channel_config(&channels[i]);
    if (ret != ESP_OK) {
      ESP_LOGE(TAG, "Loi cau hinh LEDC Channel %d (GPIO %d): %s",
               channels[i].channel, channels[i].gpio_num, esp_err_to_name(ret));
      return ret;
    }
  }

  motor_stop();

  ESP_LOGI(TAG,
           "Motor driver khoi tao thanh cong! (Left: GPIO %d, %d | Right: GPIO "
           "%d, %d)",
           MOTOR_L_A_PIN, MOTOR_L_B_PIN, MOTOR_R_A_PIN, MOTOR_R_B_PIN);
  return ESP_OK;
}

esp_err_t motor_set_raw_duty(motor_id_t motor, int16_t raw_duty) {
  if (raw_duty > MOTOR_MAX_DUTY) {
    raw_duty = MOTOR_MAX_DUTY;
  } else if (raw_duty < -MOTOR_MAX_DUTY) {
    raw_duty = -MOTOR_MAX_DUTY;
  }

  ledc_channel_t ch_a, ch_b;
  if (motor == MOTOR_LEFT) {
    ch_a = MOTOR_L_A_CHANNEL;
    ch_b = MOTOR_L_B_CHANNEL;
  } else if (motor == MOTOR_RIGHT) {
    ch_a = MOTOR_R_A_CHANNEL;
    ch_b = MOTOR_R_B_CHANNEL;
  } else {
    return ESP_ERR_INVALID_ARG;
  }

  uint32_t duty_a = 0;
  uint32_t duty_b = 0;

  if (raw_duty > 0) {

    duty_a = (uint32_t)raw_duty;
    duty_b = 0;
  } else if (raw_duty < 0) {

    duty_a = 0;
    duty_b = (uint32_t)(-raw_duty);
  } else {
    duty_a = 0;
    duty_b = 0;
  }

  esp_err_t ret = ledc_set_duty(MOTOR_LEDC_MODE, ch_a, duty_a);
  if (ret == ESP_OK)
    ret = ledc_update_duty(MOTOR_LEDC_MODE, ch_a);
  if (ret != ESP_OK)
    return ret;

  ret = ledc_set_duty(MOTOR_LEDC_MODE, ch_b, duty_b);
  if (ret == ESP_OK)
    ret = ledc_update_duty(MOTOR_LEDC_MODE, ch_b);

  return ret;
}

esp_err_t motor_set_speed(motor_id_t motor, int16_t speed) {
  if (speed > 100)
    speed = 100;
  if (speed < -100)
    speed = -100;

  int16_t raw_duty = (int16_t)((speed * MOTOR_MAX_DUTY) / 100);
  return motor_set_raw_duty(motor, raw_duty);
}

static int constrain_val(int val, int min_val, int max_val) {
  if (val < min_val) return min_val;
  if (val > max_val) return max_val;
  return val;
}

esp_err_t motor_drive(int16_t left_speed, int16_t right_speed) {
  // Constrain tốc độ theo thực nghiệm xe:
  // Trái: [-140, 140], Phải: [-130, 130]
  int speedLeft = constrain_val((int)left_speed, -140, 140);
  int speedRight = constrain_val((int)right_speed, -130, 130);

  esp_err_t ret1 = motor_set_speed(MOTOR_LEFT, (int16_t)speedLeft);
  esp_err_t ret2 = motor_set_speed(MOTOR_RIGHT, (int16_t)speedRight);
  return (ret1 == ESP_OK) ? ret2 : ret1;
}

esp_err_t motor_stop(void) {
  esp_err_t ret1 = motor_set_raw_duty(MOTOR_LEFT, 0);
  esp_err_t ret2 = motor_set_raw_duty(MOTOR_RIGHT, 0);
  return (ret1 == ESP_OK) ? ret2 : ret1;
}

esp_err_t motor_brake(void) {
  esp_err_t ret;
  ledc_channel_t channels[4] = {MOTOR_L_A_CHANNEL, MOTOR_L_B_CHANNEL,
                                MOTOR_R_A_CHANNEL, MOTOR_R_B_CHANNEL};

  for (int i = 0; i < 4; i++) {
    ret = ledc_set_duty(MOTOR_LEDC_MODE, channels[i], MOTOR_MAX_DUTY);
    if (ret == ESP_OK)
      ret = ledc_update_duty(MOTOR_LEDC_MODE, channels[i]);
    if (ret != ESP_OK)
      return ret;
  }
  return ESP_OK;
}
