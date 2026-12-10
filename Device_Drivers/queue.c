#include "queue.h"

void Queue_Init(Queue_t *q)
{
    q->front = 0;
    q->rear  = 0;
    q->count = 0;
}

bool Queue_Enqueue(Queue_t *q, float data)
{
    if(Queue_IsFull(q))
    {
        return false; // 队列满，入队失败
    }
    q->buf[q->rear] = data;
    q->rear = (q->rear + 1) % QUEUE_MAX_LEN;
    q->count++;
    return true;
}

bool Queue_Dequeue(Queue_t *q, float *pData)
{
    if(Queue_IsEmpty(q))
    {
        return false; // 队列空，出队失败
    }
    *pData = q->buf[q->front];
    q->front = (q->front + 1) % QUEUE_MAX_LEN;
    q->count--;
    return true;
}

bool Queue_IsFull(Queue_t *q)
{
    return (q->count >= QUEUE_MAX_LEN);
}

bool Queue_IsEmpty(Queue_t *q)
{
    return (q->count == 0);
}

uint16_t Queue_GetCount(Queue_t *q)
{
    return q->count;
}

void Queue_Clear(Queue_t *q)
{
    q->front = 0;
    q->rear  = 0;
    q->count = 0;
}
