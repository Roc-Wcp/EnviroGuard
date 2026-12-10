#ifndef APP_SENSOR_H
#define APP_SENSOR_H

#include "stm32f1xx_hal.h"
#include "bh1750_driver.h"
#include "sht30_driver.h"
#include "data_filter.h"

HAL_StatusTypeDef app_sensor_init(void);

/*
 * 非阻塞采集接口：HAL_BUSY 表示仍在等待转换，HAL_OK 表示输出了一帧新数据。
 * 其他返回值表示外设通信失败，输出对象不会被更新。
 */
HAL_StatusTypeDef app_sensor_get_data(env_data_t *sensor_data,
                                      sensor_raw_t *raw_data);

#endif
