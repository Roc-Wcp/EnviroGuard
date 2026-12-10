#ifndef APP_OLED_H
#define APP_OLED_H

#include "stm32f1xx_hal.h"
#include "OLED.h"
#include "data_structure.h"

void app_oled_init(void);

/* 主循环反复调用；HAL_BUSY 表示上电等待或重试间隔尚未结束。 */
HAL_StatusTypeDef app_oled_update(void);
HAL_StatusTypeDef app_oled_show_data(const env_data_t *oled_data);

#endif
