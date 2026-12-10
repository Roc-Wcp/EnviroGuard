#ifndef QUEUE_H
#define QUEUE_H

#include <stdint.h>
#include <stdbool.h>

// 队列最大长度，根据你的需求修改
#define QUEUE_MAX_LEN 8

typedef struct
{
    float buf[QUEUE_MAX_LEN];
    uint16_t front;   // 队头下标，取数据
    uint16_t rear;    // 队尾下标，放数据
    uint16_t count;   // 当前有效数据个数
} Queue_t;

// 函数声明
void Queue_Init(Queue_t *q);
bool Queue_Enqueue(Queue_t *q, float data);
bool Queue_Dequeue(Queue_t *q, float *pData);
bool Queue_IsFull(Queue_t *q);
bool Queue_IsEmpty(Queue_t *q);
uint16_t Queue_GetCount(Queue_t *q);
void Queue_Clear(Queue_t *q);

#endif
