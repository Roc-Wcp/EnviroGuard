#include "sht30_driver.h"

extern I2C_HandleTypeDef hi2c1;

HAL_StatusTypeDef SHT30_StartMeasurement(void)
{
    uint8_t measurement[2] = {SHT30_MEASUREMENT_MSB, SHT30_MEASUREMENT_LSB};

    return HAL_I2C_Master_Transmit(&hi2c1,
                                   SHT30_SLAVE_ADDR,
                                   measurement,
                                   2U,
                                   SHT30_I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef SHT30_Init(void)
{
    /* 不在驱动内延时；首次读取由 app_sensor 等待 BH1750/SHT30 中最长的时间。 */
    return SHT30_StartMeasurement();
}

HAL_StatusTypeDef SHT30_Read(uint8_t *data_receive)
{
    if (data_receive == NULL)
    {
        return HAL_ERROR;
    }

    /* 调用者必须已等待 SHT30_MEASUREMENT_TIME_MS，本函数不发送重复命令。 */
    return HAL_I2C_Master_Receive(&hi2c1,
                                  SHT30_SLAVE_ADDR,
                                  data_receive,
                                  6U,
                                  SHT30_I2C_TIMEOUT_MS);
}
