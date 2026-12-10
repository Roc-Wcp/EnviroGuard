#include "data_filter.h"
#include <stddef.h>

void data_filter_init(data_filter_t *filter)
{
    if (filter == NULL)
    {
        return;
    }

    Queue_Init(&filter->lux_queue);
    Queue_Init(&filter->temp_queue);
    Queue_Init(&filter->hum_queue);
}

static void data_sensor_update(Queue_t *q, float data_update)
{
    float data_del;

    /* 队列满则先出队丢掉最旧数据，保持固定长度的滑动窗口。 */
    if (Queue_IsFull(q))
    {
        (void)Queue_Dequeue(q, &data_del);
    }
    (void)Queue_Enqueue(q, data_update);
}

void data_filter_sensor(data_filter_t *filter,
                        const env_data_t *input,
                        env_data_t *output)
{
    float data_lux_sum = 0.0f;
    float data_temp_sum = 0.0f;
    float data_hum_sum = 0.0f;
    uint16_t valid_cnt;
    uint16_t i;

    if ((filter == NULL) || (input == NULL) || (output == NULL))
    {
        return;
    }

    data_sensor_update(&filter->lux_queue, input->lux);
    data_sensor_update(&filter->temp_queue, input->temp);
    data_sensor_update(&filter->hum_queue, input->humi);

    /* 三个队列同步更新，因此可使用任意一个队列的有效元素个数。 */
    valid_cnt = Queue_GetCount(&filter->lux_queue);
    if (valid_cnt == 0U)
    {
        *output = *input;
        return;
    }

    for (i = 0U; i < valid_cnt; i++)
    {
        uint16_t idx_lux = (filter->lux_queue.front + i) % QUEUE_MAX_LEN;
        uint16_t idx_temp = (filter->temp_queue.front + i) % QUEUE_MAX_LEN;
        uint16_t idx_hum = (filter->hum_queue.front + i) % QUEUE_MAX_LEN;

        data_lux_sum += filter->lux_queue.buf[idx_lux];
        data_temp_sum += filter->temp_queue.buf[idx_temp];
        data_hum_sum += filter->hum_queue.buf[idx_hum];
    }

    output->lux = data_lux_sum / valid_cnt;
    output->temp = data_temp_sum / valid_cnt;
    output->humi = data_hum_sum / valid_cnt;
}
