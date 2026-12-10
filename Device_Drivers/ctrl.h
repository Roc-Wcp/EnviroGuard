#ifndef CTRL_H
#define CTRL_H

#include "stm32f1xx_hal.h"

#define BUZZER_PIN   GPIO_PIN_2
#define BUZZER_PORT  GPIOA
#define LIGHT_PIN    GPIO_PIN_3
#define LIGHT_PORT   GPIOA

#define LIGHT_ON()     HAL_GPIO_WritePin(LIGHT_PORT, LIGHT_PIN, GPIO_PIN_SET)
#define LIGHT_OFF()    HAL_GPIO_WritePin(LIGHT_PORT, LIGHT_PIN, GPIO_PIN_RESET)
#define BUZZER_ON()    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_RESET)
#define BUZZER_OFF()   HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_SET)

typedef enum Fan_Strength_type {
    low,
    medium,
    high
} Fan_Strength;

HAL_StatusTypeDef Fan_Init(void);
void Fan_On(Fan_Strength fan_strength);
void Fan_Off(void);

#endif

