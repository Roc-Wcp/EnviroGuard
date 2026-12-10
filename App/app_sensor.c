#include "app_sensor.h"

typedef enum {
    APP_SENSOR_UNINITIALIZED = 0,
    APP_SENSOR_WAIT_INITIAL,
    APP_SENSOR_IDLE,
    APP_SENSOR_WAIT_MEASUREMENT,
    APP_SENSOR_READY_TO_READ
} app_sensor_state_t;

typedef struct {
    data_filter_t filter;
    app_sensor_state_t state;
    uint32_t wait_until;
} app_sensor_context_t;

static app_sensor_context_t sensor_context;

static bool app_sensor_time_reached(uint32_t deadline)
{
    /* 差值比较可正确处理 HAL_GetTick 的32位回绕。 */
    return ((int32_t)(HAL_GetTick() - deadline) >= 0);
}

HAL_StatusTypeDef app_sensor_init(void)
{
    HAL_StatusTypeDef status;

    sensor_context.state = APP_SENSOR_UNINITIALIZED;
    data_filter_init(&sensor_context.filter);

    status = BH1750_Init();
    if (status != HAL_OK)
    {
        return status;
    }

    status = SHT30_Init();
    if (status != HAL_OK)
    {
        return status;
    }

    /* 两个传感器并行转换，首次只等待较长的 BH1750 转换时间。 */
    sensor_context.wait_until = HAL_GetTick() + BH1750_FIRST_MEASUREMENT_DELAY_MS;
    sensor_context.state = APP_SENSOR_WAIT_INITIAL;
    return HAL_OK;
}

HAL_StatusTypeDef app_sensor_get_data(env_data_t *sensor_data,
                                      sensor_raw_t *raw_data)
{
    uint8_t data_receive_bh1750[2] = {0U};
    uint8_t data_receive_sht30[6] = {0U};
    env_data_t sample;
    HAL_StatusTypeDef status;
    float lux;

    if ((sensor_data == NULL) || (raw_data == NULL))
    {
        return HAL_ERROR;
    }

    switch (sensor_context.state)
    {
    case APP_SENSOR_UNINITIALIZED:
        status = app_sensor_init();
        return (status == HAL_OK) ? HAL_BUSY : status;

    case APP_SENSOR_WAIT_INITIAL:
        if (!app_sensor_time_reached(sensor_context.wait_until))
        {
            return HAL_BUSY;
        }
        sensor_context.state = APP_SENSOR_READY_TO_READ;
        break;

    case APP_SENSOR_IDLE:
        status = SHT30_StartMeasurement();
        if (status != HAL_OK)
        {
            return status;
        }
        sensor_context.wait_until = HAL_GetTick() + SHT30_MEASUREMENT_TIME_MS;
        sensor_context.state = APP_SENSOR_WAIT_MEASUREMENT;
        return HAL_BUSY;

    case APP_SENSOR_WAIT_MEASUREMENT:
        if (!app_sensor_time_reached(sensor_context.wait_until))
        {
            return HAL_BUSY;
        }
        sensor_context.state = APP_SENSOR_READY_TO_READ;
        break;

    case APP_SENSOR_READY_TO_READ:
        break;

    default:
        sensor_context.state = APP_SENSOR_UNINITIALIZED;
        return HAL_ERROR;
    }

    /* 到达这里表示转换等待已经结束，本函数内没有任何 HAL_Delay。 */
    status = BH1750_Read(data_receive_bh1750);
    if (status != HAL_OK)
    {
        sensor_context.state = APP_SENSOR_IDLE;
        return status;
    }

    status = SHT30_Read(data_receive_sht30);
    if (status != HAL_OK)
    {
        sensor_context.state = APP_SENSOR_IDLE;
        return status;
    }

    raw_data->temp = ((uint16_t)data_receive_sht30[0] << 8) |
                     data_receive_sht30[1];
    raw_data->humi = ((uint16_t)data_receive_sht30[3] << 8) |
                     data_receive_sht30[4];
    raw_data->lux = ((uint16_t)data_receive_bh1750[0] << 8) |
                    data_receive_bh1750[1];

    lux = (float)raw_data->lux / 1.2f;
    sample.lux = (float)(uint32_t)(lux + 0.5f);
    sample.temp = -45.0f + 175.0f * (float)raw_data->temp / 65535.0f;
    sample.humi = 100.0f * (float)raw_data->humi / 65535.0f;

    data_filter_sensor(&sensor_context.filter, &sample, sensor_data);
    sensor_context.state = APP_SENSOR_IDLE;
    return HAL_OK;
}

