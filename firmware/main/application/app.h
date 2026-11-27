#ifndef __APP_H__
#define __APP_H__

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "line_sensor.h"

typedef enum {
    IDLE = 0,
    RUN,
    WIN,
    STOP,
    CAL,
} t_state;

typedef struct {
    t_state next_state;
    t_state state;
} app;

void app_init(void);
esp_err_t app_set_state(t_state next_state);
void app_set_line_sensor_data(const line_sensor_data_t *line_data);
void app_get_line_sensor_data(line_sensor_data_t *out);
void app_set_base_speed(int16_t speed);
int16_t app_get_base_speed(void);
void app_process(void);
t_state app_get_state(void);
const char *app_state_name(t_state state);

// PID chong giut & cau hinh chay (luu NVS)
void app_set_kp(float kp);
void app_set_ki(float ki);
void app_set_kd(float kd);
void app_set_smooth(uint8_t smooth_level); // 1 (nhanh) .. 10 (rat muot / chong giut)
uint8_t app_get_smooth(void);
void app_set_white_stop(bool enable);      // true = gap vung TRANG thi dung lai
bool app_get_white_stop(void);
void app_get_pid(float *kp, float *ki, float *kd);
esp_err_t app_pid_save(void);

#endif // __APP_H__
