#include "bh1750_driver.h"

extern I2C_HandleTypeDef hi2c1;

/*
 * 打开电源：
 * START -> 地址+写 -> 0x01(Power On) -> STOP
 */
static HAL_StatusTypeDef Power_on(void)
{
    uint8_t command = POWER_ON;

    return HAL_I2C_Master_Transmit(
        &hi2c1,
        BH1750_SLAVE_ADDR,
        &command,
        1U,
        BH1750_I2C_TIMEOUT_MS
    );
}

/*
 * 设置为连续高分辨率模式：
 * START -> 地址+写 -> 0x10(Continuous H-Res) -> STOP
 */
static HAL_StatusTypeDef BH1750_StartContinuousHighRes(void)
{
    uint8_t command = BH1750_MODE_CONTINUOUS_HIGH_RES;

    return HAL_I2C_Master_Transmit(
        &hi2c1,
        BH1750_SLAVE_ADDR,
        &command,
        1U,
        BH1750_I2C_TIMEOUT_MS
    );
}

/*
 * 初始化 BH1750。
 *
 * 返回值：
 * HAL_OK      初始化成功
 * HAL_BUSY    I2C 正忙
 * HAL_TIMEOUT 通信超时
 * HAL_ERROR   设备无应答或发生其他通信错误
 */
HAL_StatusTypeDef BH1750_Init(void)
{
    HAL_StatusTypeDef status;

    /* 打开电源 */
    status = Power_on();
    if (status != HAL_OK)
    {
        return status;
    }

    /* 设置为连续高分辨率模式 */
    status = BH1750_StartContinuousHighRes();
    if (status != HAL_OK)
    {
        return status;
    }

    /*
     * 连续高分辨率模式最大转换时间约180 ms。
     * 这里不调用 HAL_Delay；app_sensor 使用 HAL_GetTick 非阻塞等待后再读取。
     */
    return HAL_OK;
}

/*
 * 读取两个字节的原始数据：
 * START -> 地址+读 -> 接收高字节 -> ACK
 *                  -> 接收低字节 -> NACK -> STOP
 *
 * data_receive 必须指向至少 2 个字节的有效缓冲区。
 * data_receive[0]：高字节
 * data_receive[1]：低字节
 */
HAL_StatusTypeDef BH1750_Read(uint8_t *data_receive)
{
    if (data_receive == NULL)
    {
        return HAL_ERROR;
    }

    return HAL_I2C_Master_Receive(
        &hi2c1,
        BH1750_SLAVE_ADDR,
        data_receive,
        2U,
        BH1750_I2C_TIMEOUT_MS
    );
}
