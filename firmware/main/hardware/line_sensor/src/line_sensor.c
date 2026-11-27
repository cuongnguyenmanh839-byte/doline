#include "line_sensor.h"

#include "board_config.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

#include <stdlib.h>
#include <string.h>

static const char *TAG = "LINE_SENSOR";
static const char *NVS_NAMESPACE = "doline";
static const char *NVS_KEY_CAL = "cal_2step_v1";

#define CAL_DURATION_MS 5000 // Lay mau lien tuc 5 giay
#define CAL_MIN_DIFF 80
#define LINE_FOUND_SUM 280

static adc_oneshot_unit_handle_t s_adc_handle;
static portMUX_TYPE s_cal_lock = portMUX_INITIALIZER_UNLOCKED;

static line_cal_t s_cal = {
    .black_val = {400, 400, 400, 400},
    .white_val = {3200, 3200, 3200, 3200},
    .threshold = {LINE_SENSOR_THRESHOLD, LINE_SENSOR_THRESHOLD,
                  LINE_SENSOR_THRESHOLD, LINE_SENSOR_THRESHOLD},
    .has_black = 0,
    .has_white = 0,
    .calibrated = 0,
};

// Bien lay mau trung binh 5 giay
static line_cal_phase_t s_phase = CAL_PHASE_IDLE;
static TickType_t s_phase_start = 0;
static uint64_t s_acc_sum[LINE_SENSOR_COUNT] = {0};
static uint32_t s_acc_cnt = 0;
static uint16_t s_pending_vals[LINE_SENSOR_COUNT] = {0};

static const int16_t s_weights[LINE_SENSOR_COUNT] = {-LINE_POS_MAX, -500, 500,
                                                     LINE_POS_MAX};

typedef struct {
  adc_channel_t channel;
  int gpio;
} line_sensor_channel_t;

static const line_sensor_channel_t s_channels[LINE_SENSOR_COUNT] = {
    {ADC_CHANNEL_4, LINE_S1_PIN},
    {ADC_CHANNEL_3, LINE_S2_PIN},
    {ADC_CHANNEL_1, LINE_S3_PIN},
    {ADC_CHANNEL_0, LINE_S4_PIN},
};

static inline line_color_t classify_sensor(int raw_value, uint16_t blk,
                                           uint16_t wht, uint16_t thr) {
  bool black_is_lower = (blk <= wht);
  bool is_black = black_is_lower ? (raw_value < thr) : (raw_value > thr);
  return is_black ? BLACK : WHITE;
}

line_color_t line_sensor_get_color(int raw_value) {
  return (raw_value < LINE_SENSOR_THRESHOLD) ? BLACK : WHITE;
}

const char *line_sensor_color_to_string(line_color_t color) {
  return color == BLACK ? "BLACK" : "WHITE";
}

static void recompute_thresholds_locked(void) {
  uint8_t ok = 0;
  for (int i = 0; i < LINE_SENSOR_COUNT; ++i) {
    int diff = abs((int)s_cal.white_val[i] - (int)s_cal.black_val[i]);
    if (s_cal.has_black && s_cal.has_white && diff >= CAL_MIN_DIFF) {
      s_cal.threshold[i] =
          (uint16_t)(((uint32_t)s_cal.black_val[i] + s_cal.white_val[i]) / 2);
      ok++;
    }
  }
  s_cal.calibrated = (ok == LINE_SENSOR_COUNT) ? 1 : 0;
}

esp_err_t line_sensor_cal_load(void) {
  nvs_handle_t handle;
  esp_err_t ret = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
  if (ret != ESP_OK) return ret;

  line_cal_t loaded;
  size_t len = sizeof(loaded);
  ret = nvs_get_blob(handle, NVS_KEY_CAL, &loaded, &len);
  nvs_close(handle);

  if (ret == ESP_OK && len == sizeof(loaded)) {
    portENTER_CRITICAL(&s_cal_lock);
    s_cal = loaded;
    portEXIT_CRITICAL(&s_cal_lock);
    ESP_LOGI(TAG, "Da nap cali NVS: T=[%u,%u,%u,%u] cal=%u",
             loaded.threshold[0], loaded.threshold[1], loaded.threshold[2],
             loaded.threshold[3], loaded.calibrated);
  }
  return ret;
}

esp_err_t line_sensor_cal_save(void) {
  line_cal_t snap;
  portENTER_CRITICAL(&s_cal_lock);
  snap = s_cal;
  portEXIT_CRITICAL(&s_cal_lock);

  nvs_handle_t handle;
  esp_err_t ret = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (ret != ESP_OK) return ret;
  ret = nvs_set_blob(handle, NVS_KEY_CAL, &snap, sizeof(snap));
  if (ret == ESP_OK) ret = nvs_commit(handle);
  nvs_close(handle);
  ESP_LOGI(TAG, "Luu cali NVS (%s): T=[%u,%u,%u,%u] cal=%u",
           esp_err_to_name(ret), snap.threshold[0], snap.threshold[1],
           snap.threshold[2], snap.threshold[3], snap.calibrated);
  return ret;
}

void line_sensor_cal_start_black_5s(void) {
  portENTER_CRITICAL(&s_cal_lock);
  memset(s_acc_sum, 0, sizeof(s_acc_sum));
  s_acc_cnt = 0;
  s_phase = CAL_PHASE_BLACK_RUN;
  s_phase_start = xTaskGetTickCount();
  portEXIT_CRITICAL(&s_cal_lock);
  ESP_LOGI(TAG, "Bat dau lay mau LINE DEN trong 5 giay...");
}

esp_err_t line_sensor_cal_save_black(void) {
  portENTER_CRITICAL(&s_cal_lock);
  if (s_acc_cnt > 0) {
    for (int i = 0; i < LINE_SENSOR_COUNT; ++i) {
      s_pending_vals[i] = (uint16_t)(s_acc_sum[i] / s_acc_cnt);
    }
  }
  for (int i = 0; i < LINE_SENSOR_COUNT; ++i) {
    s_cal.black_val[i] = s_pending_vals[i];
  }
  s_cal.has_black = 1;
  s_phase = CAL_PHASE_IDLE;
  recompute_thresholds_locked();
  portEXIT_CRITICAL(&s_cal_lock);
  ESP_LOGI(TAG, "Da luu mau DEN: [%u,%u,%u,%u]", s_cal.black_val[0],
           s_cal.black_val[1], s_cal.black_val[2], s_cal.black_val[3]);
  return line_sensor_cal_save();
}

void line_sensor_cal_start_white_5s(void) {
  portENTER_CRITICAL(&s_cal_lock);
  memset(s_acc_sum, 0, sizeof(s_acc_sum));
  s_acc_cnt = 0;
  s_phase = CAL_PHASE_WHITE_RUN;
  s_phase_start = xTaskGetTickCount();
  portEXIT_CRITICAL(&s_cal_lock);
  ESP_LOGI(TAG, "Bat dau lay mau LINE TRANG trong 5 giay...");
}

esp_err_t line_sensor_cal_save_white(void) {
  portENTER_CRITICAL(&s_cal_lock);
  if (s_acc_cnt > 0) {
    for (int i = 0; i < LINE_SENSOR_COUNT; ++i) {
      s_pending_vals[i] = (uint16_t)(s_acc_sum[i] / s_acc_cnt);
    }
  }
  for (int i = 0; i < LINE_SENSOR_COUNT; ++i) {
    s_cal.white_val[i] = s_pending_vals[i];
  }
  s_cal.has_white = 1;
  s_phase = CAL_PHASE_IDLE;
  recompute_thresholds_locked();
  portEXIT_CRITICAL(&s_cal_lock);
  ESP_LOGI(TAG, "Da luu mau TRANG: [%u,%u,%u,%u]", s_cal.white_val[0],
           s_cal.white_val[1], s_cal.white_val[2], s_cal.white_val[3]);
  return line_sensor_cal_save();
}

esp_err_t line_sensor_cal_reset(void) {
  portENTER_CRITICAL(&s_cal_lock);
  for (int i = 0; i < LINE_SENSOR_COUNT; ++i) {
    s_cal.black_val[i] = 400;
    s_cal.white_val[i] = 3200;
    s_cal.threshold[i] = LINE_SENSOR_THRESHOLD;
  }
  s_cal.has_black = 0;
  s_cal.has_white = 0;
  s_cal.calibrated = 0;
  s_phase = CAL_PHASE_IDLE;
  portEXIT_CRITICAL(&s_cal_lock);
  return line_sensor_cal_save();
}

void line_sensor_get_cal_status(line_cal_t *out, line_cal_phase_t *phase,
                                uint8_t *sec_left) {
  portENTER_CRITICAL(&s_cal_lock);
  if (out) *out = s_cal;
  if (phase) *phase = s_phase;
  if (sec_left) {
    if (s_phase == CAL_PHASE_BLACK_RUN || s_phase == CAL_PHASE_WHITE_RUN) {
      uint32_t elapsed =
          (uint32_t)((xTaskGetTickCount() - s_phase_start) * portTICK_PERIOD_MS);
      if (elapsed >= CAL_DURATION_MS) {
        *sec_left = 0;
      } else {
        *sec_left = (uint8_t)((CAL_DURATION_MS - elapsed + 999) / 1000);
      }
    } else {
      *sec_left = 0;
    }
  }
  portEXIT_CRITICAL(&s_cal_lock);
}

esp_err_t line_sensor_init(void) {
  if (s_adc_handle != NULL) return ESP_OK;

  const adc_oneshot_unit_init_cfg_t unit_config = {
      .unit_id = ADC_UNIT_1,
      .ulp_mode = ADC_ULP_MODE_DISABLE,
  };
  esp_err_t ret = adc_oneshot_new_unit(&unit_config, &s_adc_handle);
  if (ret != ESP_OK) return ret;

  const adc_oneshot_chan_cfg_t channel_config = {
      .atten = ADC_ATTEN_DB_12,
      .bitwidth = ADC_BITWIDTH_DEFAULT,
  };
  for (size_t i = 0; i < LINE_SENSOR_COUNT; ++i) {
    ret = adc_oneshot_config_channel(s_adc_handle, s_channels[i].channel,
                                     &channel_config);
    if (ret != ESP_OK) {
      adc_oneshot_del_unit(s_adc_handle);
      s_adc_handle = NULL;
      return ret;
    }
  }

  line_sensor_cal_load();
  ESP_LOGI(TAG, "4 mat line san sang (S1/S2/S3/S4: GPIO 4/3/1/0, ADC1)");
  return ESP_OK;
}

esp_err_t line_sensor_read(line_sensor_data_t *data) {
  if (s_adc_handle == NULL || data == NULL) return ESP_ERR_INVALID_STATE;

  int32_t sums[LINE_SENSOR_COUNT] = {0};
  for (uint8_t s = 0; s < LINE_SENSOR_SAMPLE_COUNT; ++s) {
    for (size_t i = 0; i < LINE_SENSOR_COUNT; ++i) {
      int raw = 0;
      esp_err_t ret = adc_oneshot_read(s_adc_handle, s_channels[i].channel, &raw);
      if (ret != ESP_OK) return ret;
      if (raw < 0) raw = 0;
      if (raw > 4095) raw = 4095;
      sums[i] += raw;
    }
  }

  uint16_t vals[LINE_SENSOR_COUNT];
  for (size_t i = 0; i < LINE_SENSOR_COUNT; ++i) {
    vals[i] = (uint16_t)(sums[i] / LINE_SENSOR_SAMPLE_COUNT);
  }

  // Cap nhat bo lay mau 5 giay neu dang o che do CALI
  line_cal_t snap;
  portENTER_CRITICAL(&s_cal_lock);
  if (s_phase == CAL_PHASE_BLACK_RUN || s_phase == CAL_PHASE_WHITE_RUN) {
    for (size_t i = 0; i < LINE_SENSOR_COUNT; ++i) {
      s_acc_sum[i] += vals[i];
    }
    s_acc_cnt++;
    uint32_t elapsed =
        (uint32_t)((xTaskGetTickCount() - s_phase_start) * portTICK_PERIOD_MS);
    if (elapsed >= CAL_DURATION_MS) {
      for (size_t i = 0; i < LINE_SENSOR_COUNT; ++i) {
        s_pending_vals[i] = (uint16_t)(s_acc_sum[i] / s_acc_cnt);
      }
      s_phase = (s_phase == CAL_PHASE_BLACK_RUN) ? CAL_PHASE_BLACK_READY
                                                 : CAL_PHASE_WHITE_READY;
    }
  }
  snap = s_cal;
  portEXIT_CRITICAL(&s_cal_lock);

  data->mattrai_1 = vals[0];
  data->mattrai_2 = vals[1];
  data->matphai_2 = vals[2];
  data->matphai_1 = vals[3];

  line_color_t colors[LINE_SENSOR_COUNT];
  uint8_t white_cnt = 0;
  for (size_t i = 0; i < LINE_SENSOR_COUNT; ++i) {
    colors[i] = classify_sensor(vals[i], snap.black_val[i], snap.white_val[i],
                                snap.threshold[i]);
    if (colors[i] == WHITE) white_cnt++;
  }
  data->mattrai_1_color = colors[0];
  data->mattrai_2_color = colors[1];
  data->matphai_2_color = colors[2];
  data->matphai_1_color = colors[3];
  data->all_white = (white_cnt == LINE_SENSOR_COUNT) ? 1 : 0;

  int32_t weighted = 0;
  int32_t total = 0;
  for (size_t i = 0; i < LINE_SENSOR_COUNT; ++i) {
    int32_t n;
    int32_t span = (int32_t)snap.white_val[i] - (int32_t)snap.black_val[i];
    if (snap.calibrated && abs(span) >= CAL_MIN_DIFF) {
      n = ((int32_t)snap.white_val[i] - (int32_t)vals[i]) * 1000 / span;
      if (n < 0) n = 0;
      if (n > 1000) n = 1000;
      if (n < 90) n = 0;
    } else {
      n = (colors[i] == BLACK) ? 1000 : 0;
    }
    data->norm[i] = (int16_t)n;
    weighted += n * s_weights[i];
    total += n;
  }

  if (total >= LINE_FOUND_SUM) {
    data->line_found = 1;
    data->position = (int16_t)(weighted / total);
  } else {
    data->line_found = 0;
    data->position = 0;
  }
  return ESP_OK;
}

esp_err_t line_sensor_deinit(void) {
  if (s_adc_handle == NULL) return ESP_OK;
  esp_err_t ret = adc_oneshot_del_unit(s_adc_handle);
  if (ret == ESP_OK) s_adc_handle = NULL;
  return ret;
}
