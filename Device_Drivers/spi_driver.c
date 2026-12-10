#include "spi_driver.h"
#include <stdbool.h>

extern SPI_HandleTypeDef hspi1;

typedef enum {
    W25Q64_STAGE_IDLE = 0,
    W25Q64_STAGE_ERASING,
    W25Q64_STAGE_PROGRAMMING,
    W25Q64_STAGE_WAIT_PROGRAM
} W25Q64_WriteStage;

static W25Q64_WriteStage write_stage = W25Q64_STAGE_IDLE;

/* 所有 SPI 辅助函数都在退出前释放片选，包括 HAL 返回错误的路径。 */
static HAL_StatusTypeDef W25Q64_transfer(uint8_t *tx, uint8_t *rx, uint16_t len)
{
    HAL_StatusTypeDef status;

    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
    status = HAL_SPI_TransmitReceive(&hspi1, tx, rx, len, W25Q64_SPI_TIMEOUT_MS);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    return status;
}

static HAL_StatusTypeDef W25Q64_write_command_data(uint8_t *command,
                                                   uint16_t command_len,
                                                   uint8_t *data,
                                                   uint16_t data_len)
{
    HAL_StatusTypeDef status;

    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
    status = HAL_SPI_Transmit(&hspi1, command, command_len, W25Q64_SPI_TIMEOUT_MS);
    if ((status == HAL_OK) && (data != NULL) && (data_len > 0U))
    {
        status = HAL_SPI_Transmit(&hspi1, data, data_len, W25Q64_SPI_TIMEOUT_MS);
    }
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    return status;
}

HAL_StatusTypeDef W25Q64_chip_check_spi(uint8_t chip_data[3])
{
    uint8_t tx_buf[4] = {JEDEC_ID, 0xFFU, 0xFFU, 0xFFU};
    uint8_t rx_buf[4] = {0U};
    HAL_StatusTypeDef status;

    if (chip_data == NULL)
    {
        return HAL_ERROR;
    }

    status = W25Q64_transfer(tx_buf, rx_buf, 4U);
    if (status != HAL_OK)
    {
        return status;
    }

    chip_data[0] = rx_buf[1];
    chip_data[1] = rx_buf[2];
    chip_data[2] = rx_buf[3];
    return HAL_OK;
}

static HAL_StatusTypeDef W25Q64_get_status(uint8_t *status_register)
{
    uint8_t tx_buf[2] = {BUSY_STATE, 0xFFU};
    uint8_t rx_buf[2] = {0U};
    HAL_StatusTypeDef status;

    if (status_register == NULL)
    {
        return HAL_ERROR;
    }

    status = W25Q64_transfer(tx_buf, rx_buf, 2U);
    if (status == HAL_OK)
    {
        *status_register = rx_buf[1];
    }
    return status;
}

static HAL_StatusTypeDef W25Q64_write_enable_spi(void)
{
    uint8_t command = WRITE_ENABLE;

    return W25Q64_write_command_data(&command, 1U, NULL, 0U);
}

static HAL_StatusTypeDef W25Q64_erase_sector_spi(uint32_t addr)
{
    uint8_t command[4];

    command[0] = ERASE_SECTOR;
    command[1] = (uint8_t)((addr >> 16) & 0xFFU);
    command[2] = (uint8_t)((addr >> 8) & 0xFFU);
    command[3] = (uint8_t)(addr & 0xFFU);
    return W25Q64_write_command_data(command, 4U, NULL, 0U);
}

static HAL_StatusTypeDef W25Q64_page_write_spi(uint32_t addr,
                                               uint8_t *pBuf,
                                               uint16_t len)
{
    uint8_t command[4];

    command[0] = PAGE_WRITE;
    command[1] = (uint8_t)((addr >> 16) & 0xFFU);
    command[2] = (uint8_t)((addr >> 8) & 0xFFU);
    command[3] = (uint8_t)(addr & 0xFFU);
    return W25Q64_write_command_data(command, 4U, pBuf, len);
}

static HAL_StatusTypeDef W25Q64_read_spi(uint32_t addr,
                                         uint8_t *pBuf,
                                         uint16_t len)
{
    uint8_t command[4];
    HAL_StatusTypeDef status;

    command[0] = PAGE_READ;
    command[1] = (uint8_t)((addr >> 16) & 0xFFU);
    command[2] = (uint8_t)((addr >> 8) & 0xFFU);
    command[3] = (uint8_t)(addr & 0xFFU);

    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
    status = HAL_SPI_Transmit(&hspi1, command, 4U, W25Q64_SPI_TIMEOUT_MS);
    if (status == HAL_OK)
    {
        status = HAL_SPI_Receive(&hspi1, pBuf, len, W25Q64_SPI_TIMEOUT_MS);
    }
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    return status;
}

W25Q64_WriteResult W25Q64_Write(uint32_t addr, uint8_t *pBuf, uint16_t len)
{
    uint8_t status_register;
    HAL_StatusTypeDef status = HAL_OK;
    bool idle;
    bool write_enabled;

    if ((pBuf == NULL) || (len == 0U))
    {
        return W25Q64_WRITE_ERROR;
    }

    if (W25Q64_get_status(&status_register) != HAL_OK)
    {
        write_stage = W25Q64_STAGE_IDLE;
        return W25Q64_WRITE_ERROR;
    }

    idle = ((status_register & 0x01U) == 0U);
    write_enabled = ((status_register & 0x02U) == 0x02U);

    switch (write_stage)
    {
    case W25Q64_STAGE_IDLE:
        if (!idle)
        {
            return W25Q64_WRITE_IN_PROGRESS;
        }
        if (!write_enabled)
        {
            status = W25Q64_write_enable_spi();
        }
        else
        {
            status = W25Q64_erase_sector_spi(addr);
            if (status == HAL_OK)
            {
                write_stage = W25Q64_STAGE_ERASING;
            }
        }
        break;

    case W25Q64_STAGE_ERASING:
        if (idle)
        {
            status = W25Q64_write_enable_spi();
            if (status == HAL_OK)
            {
                write_stage = W25Q64_STAGE_PROGRAMMING;
            }
        }
        break;

    case W25Q64_STAGE_PROGRAMMING:
        if (idle && !write_enabled)
        {
            /* 异常掉电或外设复位后写使能可能丢失，重新使能而不是永久等待。 */
            status = W25Q64_write_enable_spi();
        }
        else if (idle && write_enabled)
        {
            status = W25Q64_page_write_spi(addr, pBuf, len);
            if (status == HAL_OK)
            {
                write_stage = W25Q64_STAGE_WAIT_PROGRAM;
            }
        }
        break;

    case W25Q64_STAGE_WAIT_PROGRAM:
        /* 不使用固定延时；只有芯片主动清除 BUSY 位才判定编程完成。 */
        if (idle)
        {
            write_stage = W25Q64_STAGE_IDLE;
            return W25Q64_WRITE_COMPLETE;
        }
        return W25Q64_WRITE_IN_PROGRESS;

    default:
        write_stage = W25Q64_STAGE_IDLE;
        return W25Q64_WRITE_ERROR;
    }

    if (status != HAL_OK)
    {
        write_stage = W25Q64_STAGE_IDLE;
        return W25Q64_WRITE_ERROR;
    }
    return W25Q64_WRITE_IN_PROGRESS;
}

/* 上层超时放弃写入时调用：状态机回到空闲，下次写入重新走完整流程。 */
void W25Q64_WriteAbort(void)
{
    write_stage = W25Q64_STAGE_IDLE;
}

W25Q64_ReadResult W25Q64_Read(uint32_t addr, uint8_t *pBuf, uint16_t len)
{
    uint8_t status_register;
    HAL_StatusTypeDef status;

    if ((pBuf == NULL) || (len == 0U))
    {
        return W25Q64_READ_ERROR;
    }

    status = W25Q64_get_status(&status_register);
    if (status != HAL_OK)
    {
        return W25Q64_READ_ERROR;
    }
    if ((status_register & 0x01U) != 0U)
    {
        return W25Q64_READ_BUSY;
    }

    status = W25Q64_read_spi(addr, pBuf, len);
    return (status == HAL_OK) ? W25Q64_READ_OK : W25Q64_READ_ERROR;
}
