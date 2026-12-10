/*
 * 回差控制规则保持原实现不变：
 * 光照高于上限关灯、低于下限开灯；湿度越限控制蜂鸣器；
 * 温度在上下限之间划分风扇档位，低于下限关闭风扇。
 */
#include "ctrl_logic.h"

Ctrl_State_LB Light_Ctrl_Logic(float data_lux, const threshold_t *threshold)
{
    if (data_lux > threshold->lux_high)
    {
        return Turn_Off_LB;
    }
    if (data_lux < threshold->lux_low)
    {
        return Turn_On;
    }
    return Keep_LB;
}

Ctrl_State_LB Buzzer_Ctrl_Logic(float data_hum, const threshold_t *threshold)
{
    if (data_hum > threshold->humi_high)
    {
        return Turn_On;
    }
    if (data_hum < threshold->humi_low)
    {
        return Turn_Off_LB;
    }
    return Keep_LB;
}

Ctrl_State_T Fan_Ctrl_Logic(float data_temp, const threshold_t *threshold)
{
    float temp_range = threshold->temp_high - threshold->temp_low;

    if (data_temp > threshold->temp_high)
    {
        return Turn_On_high;
    }
    if (data_temp > threshold->temp_low + temp_range * 2.0f / 3.0f)
    {
        return Turn_On_medium;
    }
    if (data_temp > threshold->temp_low + temp_range * 1.0f / 3.0f)
    {
        return Turn_On_low;
    }
    if (data_temp < threshold->temp_low)
    {
        return Turn_Off_T;
    }
    return Keep_T;
}
