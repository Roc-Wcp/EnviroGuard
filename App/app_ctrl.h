#ifndef APP_CTRL_H
#define APP_CTRL_H

#include "stm32f1xx_hal.h"
#include "ctrl.h"
#include "ctrl_logic.h"

HAL_StatusTypeDef CTRL_Init(void);

/* 应用层组装数据与阈值，底层控制算法和 GPIO/PWM 驱动均不拥有业务数据。 */
void CTRL(const env_data_t *sensor_data, const threshold_t *threshold);

#endif
