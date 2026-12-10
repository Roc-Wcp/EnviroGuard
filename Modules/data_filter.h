#ifndef DATA_FILTER_H
#define DATA_FILTER_H

#include "queue.h"
#include "data_structure.h"

/* 一个滤波器完整拥有自己的三组队列，调用者可以创建多个互不干扰的实例。 */
typedef struct {
    Queue_t lux_queue;
    Queue_t temp_queue;
    Queue_t hum_queue;
} data_filter_t;

void data_filter_init(data_filter_t *filter);

/* input 为本次采样值，output 为滤波结果；不再返回模块内部的全局数组。 */
void data_filter_sensor(data_filter_t *filter,
                        const env_data_t *input,
                        env_data_t *output);

#endif
