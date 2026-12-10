#include "app_ctrl.h"

HAL_StatusTypeDef CTRL_Init(void)
{
    return Fan_Init();
}

void CTRL(const env_data_t *sensor_data, const threshold_t *threshold)
{
    Ctrl_State_LB light_state;
    Ctrl_State_LB buzzer_state;
    Ctrl_State_T fan_state;

    if ((sensor_data == NULL) || (threshold == NULL))
    {
        return;
    }

    light_state = Light_Ctrl_Logic(sensor_data->lux, threshold);
    switch (light_state)
    {
    case Turn_On:
        LIGHT_ON();
        break;
    case Turn_Off_LB:
        LIGHT_OFF();
        break;
    case Keep_LB:
    default:
        break;
    }

    buzzer_state = Buzzer_Ctrl_Logic(sensor_data->humi, threshold);
    switch (buzzer_state)
    {
    case Turn_On:
        BUZZER_ON();
        break;
    case Turn_Off_LB:
        BUZZER_OFF();
        break;
    case Keep_LB:
    default:
        break;
    }

    fan_state = Fan_Ctrl_Logic(sensor_data->temp, threshold);
    switch (fan_state)
    {
    case Turn_On_low:
        Fan_On(low);
        break;
    case Turn_On_medium:
        Fan_On(medium);
        break;
    case Turn_On_high:
        Fan_On(high);
        break;
    case Turn_Off_T:
        Fan_Off();
        break;
    case Keep_T:
    default:
        break;
    }
}
