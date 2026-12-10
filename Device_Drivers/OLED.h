#ifndef OLED_H
#define OLED_H

#include "stm32f1xx_hal.h"

#define OLED_SLAVE_ADDR       0x78U
#define OLED_I2C_TIMEOUT_MS   100U

/* 所有可能访问 I2C 的接口均返回真实状态，调用者不得忽略错误。 */
HAL_StatusTypeDef OLED_Init(void);
HAL_StatusTypeDef OLED_Clear(void);
HAL_StatusTypeDef OLED_ShowChar(uint8_t Line, uint8_t Column, char Char);
HAL_StatusTypeDef OLED_ShowString(uint8_t Line, uint8_t Column, const char *String);
HAL_StatusTypeDef OLED_ShowNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);
HAL_StatusTypeDef OLED_ShowSignedNum(uint8_t Line, uint8_t Column, int32_t Number, uint8_t Length);
HAL_StatusTypeDef OLED_ShowHexNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);
HAL_StatusTypeDef OLED_ShowBinNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);

#endif

