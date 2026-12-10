#include "ctrl.h"

extern TIM_HandleTypeDef htim2;

HAL_StatusTypeDef Fan_Init(void)
{
    HAL_StatusTypeDef status = HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_2);

    if (status == HAL_OK)
    {
        __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, 0);
    }
    return status;
}

void Fan_On(Fan_Strength fan_strength)
{
    uint32_t pulse = 0;
    switch (fan_strength)
    {
    case low:
        pulse = 200;
        break;
    case medium:
        pulse = 500;
        break;
    case high:
        pulse = 800;
        break;
    default:
        pulse = 0;
        break;
    }
    
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, pulse);
}


void Fan_Off(void)
{
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, 0);
}
