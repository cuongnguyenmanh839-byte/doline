#include "app.h"

#include "esp_log.h"
#include "line_sensor.h"
#include "mortor.h"
#include "nvs.h"

#include "freertos/FreeRTOS.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>

static const char *TAG = "APP";
static const char *NVS_NAMESPACE = "doline";
static const char *NVS_KEY_PID = "pid_v2";

#define SPEED_MIN 20
#define SPEED_MAX 100
#define DEFAULT_BASE_SPEED 60
#define DEFAULT_KP 0.055f
#define DEFAULT_KI 0.0f
#define DEFAULT_KD 0.550f
#define DEFAULT_SMOOTH 6         // 1..10 (6 = em muot, chong giut tot)
#define CURVE_SLOWDOWN 0.62f     // Giam toc theo do lech va toc do dang vao cua
#define MIN_CURVE_SPEED 18.0f
#define D_FILTER_FAST 0.55f
#define D_FILTER_SMOOTH 0.22f
#define DERIVATIVE_LIMIT 900.0f
#define TURN_BOOST 1.18f
#define LINE_LOST_GRACE_TICKS 2
#define LOST_LINE_SPIN 0.78f     // Toc do xoay tim line khi mat vach o cua
#define LOST_SIDE_THRESHOLD 350  // |last_pos| >= 350 -> cua gat (quay tim line)
#define WHITE_STOP_TICKS 30      // 30 * 5ms = 150ms toan TRANG khi di thang -> DUNG
#define SEARCH_TIMEOUT_TICKS 320 // 320 * 5ms = 1.6s tim line khong thay -> DUNG an toan

typedef struct {
  float kp;
  float ki;
  float kd;
  int16_t base_speed;
  uint8_t smooth;
  uint8_t white_stop;
} pid_store_t;

static app s_app;
static line_sensor_data_t s_line_data;
static portMUX_TYPE s_line_data_lock = portMUX_INITIALIZER_UNLOCKED;

static pid_store_t s_cfg = {
    .kp = DEFAULT_KP,
    .ki = DEFAULT_KI,
    .kd = DEFAULT_KD,
    .base_speed = DEFAULT_BASE_SPEED,
    .smooth = DEFAULT_SMOOTH,
    .white_stop = 1,
};

// Trang thai PID chong giut & tim line
static float s_pos_filt = 0.0f;
static float s_prev_err = 0.0f;
static float s_prev_raw_err = 0.0f;
static float s_integral = 0.0f;
static float s_d_filt = 0.0f;
static bool s_has_prev_err = false;
static float s_out_left = 0.0f;
static float s_out_right = 0.0f;
static int16_t s_last_position = 0;
static uint16_t s_lost_ticks = 0;
static bool s_ever_saw_line = false;

static bool app_state_is_valid(t_state state) {
  return state == IDLE || state == RUN || state == WIN || state == STOP ||
         state == CAL;
}

const char *app_state_name(t_state state) {
  switch (state) {
  case IDLE:
    return "IDLE";
  case RUN:
    return "RUN";
  case WIN:
    return "WIN";
  case STOP:
    return "STOP";
  case CAL:
    return "CAL";
  default:
    return "UNKNOWN";
  }
}

static int16_t clamp_i16(int32_t v, int16_t lo, int16_t hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return (int16_t)v;
}

static float clamp_f(float v, float lo, float hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

// Gioi han gia toc (Slew-Rate Limiter) de motor khong bao gio bi giut cuc
static float slew_step(float cur, float target, float max_delta) {
  float diff = target - cur;
  if (diff > max_delta) return cur + max_delta;
  if (diff < -max_delta) return cur - max_delta;
  return target;
}

static void app_reset_controller(void) {
  s_pos_filt = 0.0f;
  s_prev_err = 0.0f;
  s_prev_raw_err = 0.0f;
  s_integral = 0.0f;
  s_d_filt = 0.0f;
  s_has_prev_err = false;
  s_out_left = 0.0f;
  s_out_right = 0.0f;
  s_last_position = 0;
  s_lost_ticks = 0;
  s_ever_saw_line = false;
}

static void app_pid_load(void) {
  nvs_handle_t handle;
  if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
    return;
  }
  pid_store_t loaded;
  size_t len = sizeof(loaded);
  if (nvs_get_blob(handle, NVS_KEY_PID, &loaded, &len) == ESP_OK &&
      len == sizeof(loaded)) {
    s_cfg = loaded;
    s_cfg.base_speed = clamp_i16(s_cfg.base_speed, SPEED_MIN, SPEED_MAX);
    if (s_cfg.smooth < 1 || s_cfg.smooth > 10) s_cfg.smooth = DEFAULT_SMOOTH;
    s_cfg.white_stop = s_cfg.white_stop ? 1 : 0;
    ESP_LOGI(TAG, "Da nap PID NVS: Kp=%d/1000 Kd=%d/1000 V=%d SM=%u WS=%u",
             (int)(s_cfg.kp * 1000), (int)(s_cfg.kd * 1000), s_cfg.base_speed,
             s_cfg.smooth, s_cfg.white_stop);
  }
  nvs_close(handle);
}

esp_err_t app_pid_save(void) {
  nvs_handle_t handle;
  esp_err_t ret = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (ret != ESP_OK) {
    return ret;
  }
  ret = nvs_set_blob(handle, NVS_KEY_PID, &s_cfg, sizeof(s_cfg));
  if (ret == ESP_OK) {
    ret = nvs_commit(handle);
  }
  nvs_close(handle);
  ESP_LOGI(TAG, "Luu PID NVS: %s", esp_err_to_name(ret));
  return ret;
}

void app_init(void) {
  s_app.state = IDLE;
  s_app.next_state = IDLE;
  app_pid_load();
  app_reset_controller();
  ESP_LOGI(TAG, "Khoi tao state: IDLE");
}

esp_err_t app_set_state(t_state next_state) {
  if (!app_state_is_valid(next_state)) {
    return ESP_ERR_INVALID_ARG;
  }
  s_app.next_state = next_state;
  return ESP_OK;
}

void app_set_base_speed(int16_t speed) {
  s_cfg.base_speed = clamp_i16(speed, SPEED_MIN, SPEED_MAX);
}

int16_t app_get_base_speed(void) { return s_cfg.base_speed; }

void app_set_kp(float kp) { s_cfg.kp = kp < 0.0f ? 0.0f : kp; }
void app_set_ki(float ki) {
  s_cfg.ki = ki < 0.0f ? 0.0f : ki;
  s_integral = 0.0f;
}
void app_set_kd(float kd) { s_cfg.kd = kd < 0.0f ? 0.0f : kd; }

void app_set_smooth(uint8_t smooth_level) {
  if (smooth_level < 1) smooth_level = 1;
  if (smooth_level > 10) smooth_level = 10;
  s_cfg.smooth = smooth_level;
}

uint8_t app_get_smooth(void) { return s_cfg.smooth; }

void app_set_white_stop(bool enable) { s_cfg.white_stop = enable ? 1 : 0; }

bool app_get_white_stop(void) { return s_cfg.white_stop != 0; }

void app_get_pid(float *kp, float *ki, float *kd) {
  if (kp) *kp = s_cfg.kp;
  if (ki) *ki = s_cfg.ki;
  if (kd) *kd = s_cfg.kd;
}

void app_set_line_sensor_data(const line_sensor_data_t *line_data) {
  if (line_data == NULL) {
    return;
  }
  portENTER_CRITICAL(&s_line_data_lock);
  s_line_data = *line_data;
  portEXIT_CRITICAL(&s_line_data_lock);
}

void app_get_line_sensor_data(line_sensor_data_t *out) {
  if (out == NULL) {
    return;
  }
  portENTER_CRITICAL(&s_line_data_lock);
  *out = s_line_data;
  portEXIT_CRITICAL(&s_line_data_lock);
}

/*
 * PD co feed-forward giam toc, vi phan tren loi raw de giam tre vao cua,
 * va giu huong cuoi cung qua mot vai mau loi khi line tam mat.
 */
static void app_run_line_follow(const line_sensor_data_t *line) {
  float base = (float)s_cfg.base_speed;
  // smooth=1 -> max_delta=15/5ms (rat nhay), smooth=10 -> max_delta=3.5/5ms (rat em)
  float max_delta = 19.0f - (float)s_cfg.smooth * 1.5f;
  float pos_alpha = 0.92f - (float)s_cfg.smooth * 0.045f;

  float target_l = 0.0f;
  float target_r = 0.0f;

  if (!line->line_found && s_lost_ticks < LINE_LOST_GRACE_TICKS &&
      s_has_prev_err) {
    // Bo qua mot mau ADC loi ngan, tranh xe doi huong dot ngot.
    s_lost_ticks++;
    float turn = clamp_f(s_cfg.kp * s_pos_filt + s_cfg.kd * s_d_filt,
                         -100.0f, 100.0f);
    target_l = clamp_f(base + turn, -100.0f, 100.0f);
    target_r = clamp_f(base - turn, -100.0f, 100.0f);
  } else if (!line->line_found) {
    s_lost_ticks++;
    s_integral = 0.0f;
    s_has_prev_err = false;

    // 1. Truong hop gap vach/vung TRANG khi dang di thang -> DUNG LAI
    if (s_cfg.white_stop && line->all_white &&
        abs(s_last_position) < LOST_SIDE_THRESHOLD &&
        s_lost_ticks >= WHITE_STOP_TICKS) {
      ESP_LOGI(TAG, "Phat hien vung/vach TRANG -> DUNG XE (WIN)");
      s_app.next_state = WIN;
      motor_stop();
      return;
    }

    // 2. Qua thoi gian tim line ma van trang -> DUNG an toan
    if (s_lost_ticks >= SEARCH_TIMEOUT_TICKS) {
      ESP_LOGI(TAG, "Mat line qua lau -> DUNG an toan");
      s_app.next_state = STOP;
      motor_stop();
      return;
    }

    // 3. Tu tim duong line ve theo huong lech cuoi cung
    float spin = base * LOST_LINE_SPIN;
    if (s_last_position <= -LOST_SIDE_THRESHOLD) {
      target_l = -spin;
      target_r = spin; // Quay trai tim lai line den
    } else if (s_last_position >= LOST_SIDE_THRESHOLD) {
      target_l = spin;
      target_r = -spin; // Quay phai tim lai line den
    } else {
      // Chua du 150ms de ket luan vung trang -> giam toc di thang em
      target_l = base * 0.45f;
      target_r = base * 0.45f;
    }
  } else {
    // Dang bam tren line DEN
    s_lost_ticks = 0;
    s_ever_saw_line = true;

    float raw_pos = (float)line->position;
    if (!s_has_prev_err) {
      s_pos_filt = raw_pos;
    } else {
      s_pos_filt = pos_alpha * raw_pos + (1.0f - pos_alpha) * s_pos_filt;
    }
    s_last_position = (int16_t)s_pos_filt;

    float err = s_pos_filt;
    // Derivative raw vi tri giup phan ung som; alpha theo muc smooth de loc nhieu.
    float d_raw = s_has_prev_err ? (raw_pos - s_prev_raw_err) : 0.0f;
    float d_alpha = D_FILTER_FAST - ((float)s_cfg.smooth - 1.0f) *
                                        (D_FILTER_FAST - D_FILTER_SMOOTH) / 9.0f;
    s_d_filt += d_alpha * (d_raw - s_d_filt);
    s_d_filt = clamp_f(s_d_filt, -DERIVATIVE_LIMIT, DERIVATIVE_LIMIT);
    s_prev_err = err;
    s_prev_raw_err = raw_pos;
    s_has_prev_err = true;

    // Integral chi tich luy khi loi nho, tranh windup va khong lam cham doi huong.
    if (fabsf(err) < 250.0f) {
      s_integral = clamp_f(s_integral + err, -5000.0f, 5000.0f);
    } else {
      s_integral *= 0.8f;
    }

    float turn = s_cfg.kp * err + s_cfg.ki * s_integral + s_cfg.kd * s_d_filt;
    float edge = fmaxf((float)line->norm[0], (float)line->norm[3]) / 1000.0f;
    turn *= 1.0f + (TURN_BOOST - 1.0f) * edge;
    float u = clamp_f(turn, -130.0f, 130.0f);

    float curvature = clamp_f(fabsf(err) / (float)LINE_POS_MAX, 0.0f, 1.0f);
    float approach = clamp_f(fabsf(d_raw) / 600.0f, 0.0f, 1.0f);
    float slow = 1.0f - CURVE_SLOWDOWN * fmaxf(curvature, 0.45f * approach);
    float v = fmaxf(MIN_CURVE_SPEED, base * slow);

    // Khi mot banh can chay lui de quay gap, cho phep pivot tai toc do thap.
    target_l = clamp_f(v + u, -100.0f, 100.0f);
    target_r = clamp_f(v - u, -100.0f, 100.0f);
  }

  // Ap dung bo gioi han gia toc chong giut cho ca 2 banh
  s_out_left = slew_step(s_out_left, target_l, max_delta);
  s_out_right = slew_step(s_out_right, target_r, max_delta);

  motor_drive(clamp_i16((int32_t)s_out_left, -100, 100),
              clamp_i16((int32_t)s_out_right, -100, 100));
}

void app_process(void) {
  line_sensor_data_t line;
  app_get_line_sensor_data(&line);

  if (s_app.state != s_app.next_state) {
    ESP_LOGI(TAG, "Chuyen state: %s -> %s", app_state_name(s_app.state),
             app_state_name(s_app.next_state));
    s_app.state = s_app.next_state;
    if (s_app.state == RUN) {
      app_reset_controller();
    } else {
      s_out_left = 0.0f;
      s_out_right = 0.0f;
      motor_stop();
    }
  }

  switch (s_app.state) {
  case IDLE:
    s_app.next_state = STOP; // Khoi dong an toan, cho bam CHAY tu app BLE
    break;

  case RUN:
    app_run_line_follow(&line);
    break;

  case STOP:
  case CAL:
  case WIN:
    motor_stop();
    break;

  default:
    s_app.state = STOP;
    s_app.next_state = STOP;
    motor_stop();
    break;
  }
}

t_state app_get_state(void) { return s_app.state; }
