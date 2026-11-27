#pragma once

#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif


#define MOTOR_L_A_PIN        GPIO_NUM_2
#define MOTOR_L_B_PIN        GPIO_NUM_10
#define MOTOR_R_A_PIN        GPIO_NUM_6
#define MOTOR_R_B_PIN        GPIO_NUM_5


#define LINE_S1_PIN          GPIO_NUM_4   
#define LINE_S2_PIN          GPIO_NUM_3   
#define LINE_S3_PIN          GPIO_NUM_1   
#define LINE_S4_PIN          GPIO_NUM_0   


#define I2C_SDA_PIN          GPIO_NUM_8
#define I2C_SCL_PIN          GPIO_NUM_9
#define I2C_PORT_NUM         I2C_NUM_0
#define I2C_FREQ_HZ          400000


#define W_LED_PIN            GPIO_NUM_20  
#define IR_LED_PIN           GPIO_NUM_21  


#define ONBOARD_LED_PIN      GPIO_NUM_8

#ifdef __cplusplus
}
#endif
