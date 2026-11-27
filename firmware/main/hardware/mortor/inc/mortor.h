#ifndef __MORTOR_H__
#define __MORTOR_H__

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { MOTOR_LEFT = 0, MOTOR_RIGHT = 1 } motor_id_t;
esp_err_t motor_init(void);

esp_err_t motor_set_speed(motor_id_t motor, int16_t speed);

esp_err_t motor_drive(int16_t left_speed, int16_t right_speed);

esp_err_t motor_set_raw_duty(motor_id_t motor, int16_t raw_duty);

esp_err_t motor_stop(void);

esp_err_t motor_brake(void);

#ifdef __cplusplus
}
#endif

#endif // __MORTOR_H__
