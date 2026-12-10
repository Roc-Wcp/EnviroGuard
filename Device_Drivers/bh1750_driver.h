#ifndef BH1750_DRIVER_H
#define BH1750_DRIVER_H

#include "stm32f1xx_hal.h"


HAL_StatusTypeDef BH1750_Init(void);
HAL_StatusTypeDef BH1750_Read(uint8_t *data_receive);

/*
 * ADDR 引脚为低电平时：
 * 7 位地址为 0x23，HAL 使用左移一位后的地址 0x46。
 */
#define BH1750_SLAVE_ADDR                       0x46U

/* I2C 通信超时时间 */
#define BH1750_I2C_TIMEOUT_MS                   100U

/* 连续高分辨率模式首次测量的最大等待时间 */
#define BH1750_FIRST_MEASUREMENT_DELAY_MS       180U

/* BH1750 命令 */
#define POWER_ON                                0x01U
#define BH1750_MODE_CONTINUOUS_HIGH_RES         0x10U

#endif
