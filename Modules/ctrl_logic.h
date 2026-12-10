#ifndef CTRL_LOGIC_H
#define CTRL_LOGIC_H

#include "data_structure.h"

typedef enum Ctrl_State_LB_type {
    Turn_On,
    Turn_Off_LB,
    Keep_LB
} Ctrl_State_LB;

typedef enum Ctrl_State_T_type {
    Turn_On_low,
    Turn_On_medium,
    Turn_On_high,
    Turn_Off_T,
    Keep_T
} Ctrl_State_T;

/* 阈值由上层显式传入，控制算法不再反向读取调度器的全局变量。 */
Ctrl_State_LB Light_Ctrl_Logic(float data_lux, const threshold_t *threshold);
Ctrl_State_LB Buzzer_Ctrl_Logic(float data_hum, const threshold_t *threshold);
Ctrl_State_T Fan_Ctrl_Logic(float data_temp, const threshold_t *threshold);

#endif
