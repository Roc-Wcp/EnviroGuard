#ifndef SHT30_DRIVER_H
#define SHT30_DRIVER_H

#include "stm32f1xx_hal.h"

#define SHT30_SLAVE_ADDR          0x88U
#define SHT30_MEASUREMENT_MSB     0x24U
#define SHT30_MEASUREMENT_LSB     0x00U
#define SHT30_I2C_TIMEOUT_MS      100U
#define SHT30_MEASUREMENT_TIME_MS 20U

HAL_StatusTypeDef SHT30_Init(void);
HAL_StatusTypeDef SHT30_StartMeasurement(void);

/* 只读取已完成的6字节测量结果，命令发送和转换等待由应用层调度。 */
HAL_StatusTypeDef SHT30_Read(uint8_t *data_receive);

#endif

