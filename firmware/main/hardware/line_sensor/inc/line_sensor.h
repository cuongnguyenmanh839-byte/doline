#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  WHITE = 0,
  BLACK = 1,
} line_color_t;

typedef enum {
  CAL_PHASE_IDLE = 0,
  CAL_PHASE_BLACK_RUN = 1,   // Dang lay mau DEN 5s
  CAL_PHASE_BLACK_READY = 2, // Da lay xong 5s DEN, cho bam LUU DEN
  CAL_PHASE_WHITE_RUN = 3,   // Dang lay mau TRANG 5s
  CAL_PHASE_WHITE_READY = 4, // Da lay xong 5s TRANG, cho bam LUU TRANG
} line_cal_phase_t;

#define LINE_SENSOR_COUNT 4
#define LINE_SENSOR_SAMPLE_COUNT 5
#define LINE_SENSOR_THRESHOLD 1800
#define LINE_POS_MAX 1500 // Vi tri line: -1500 (lech trai) .. +1500 (lech phai)

typedef struct {
  uint16_t black_val[LINE_SENSOR_COUNT];
  uint16_t white_val[LINE_SENSOR_COUNT];
  uint16_t threshold[LINE_SENSOR_COUNT];
  uint8_t has_black;
  uint8_t has_white;
  uint8_t calibrated;
} line_cal_t;

typedef struct {
  int mattrai_1;
  int mattrai_2;
  int matphai_2;
  int matphai_1;
  line_color_t mattrai_1_color;
  line_color_t mattrai_2_color;
  line_color_t matphai_2_color;
  line_color_t matphai_1_color;
  int16_t norm[LINE_SENSOR_COUNT];
  int16_t position;
  uint8_t line_found;
  uint8_t all_white;
} line_sensor_data_t;

esp_err_t line_sensor_init(void);
esp_err_t line_sensor_read(line_sensor_data_t *data);
line_color_t line_sensor_get_color(int raw_value);
const char *line_sensor_color_to_string(line_color_t color);
esp_err_t line_sensor_deinit(void);

// Cali 5 giay tung buoc: Bat dau 5s -> Bam Luu
esp_err_t line_sensor_cal_load(void);
esp_err_t line_sensor_cal_save(void);
void line_sensor_cal_start_black_5s(void);
esp_err_t line_sensor_cal_save_black(void);
void line_sensor_cal_start_white_5s(void);
esp_err_t line_sensor_cal_save_white(void);
esp_err_t line_sensor_cal_reset(void);
void line_sensor_get_cal_status(line_cal_t *out, line_cal_phase_t *phase,
                                uint8_t *sec_left);

#ifdef __cplusplus
}
#endif
