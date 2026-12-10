#ifndef SPI_DRIVER_H
#define SPI_DRIVER_H

#include "stm32f1xx_hal.h"

#define JEDEC_ID               0x9Fu
#define WRITE_ENABLE           0x06u
#define BUSY_STATE             0x05u
#define ERASE_SECTOR           0x20u
#define PAGE_WRITE             0x02u
#define PAGE_READ              0x03u
#define W25Q64_SPI_TIMEOUT_MS  50u

typedef enum {
    W25Q64_WRITE_IN_PROGRESS = 0,
    W25Q64_WRITE_COMPLETE,
    W25Q64_WRITE_ERROR
} W25Q64_WriteResult;

typedef enum {
    W25Q64_READ_OK = 0,
    W25Q64_READ_BUSY,
    W25Q64_READ_ERROR
} W25Q64_ReadResult;

HAL_StatusTypeDef W25Q64_chip_check_spi(uint8_t chip_data[3]);

/*
 * 非阻塞写入状态机：返回 IN_PROGRESS 时由主循环再次调用。
 * pBuf 必须一直有效；SPI 错误返回 WRITE_ERROR 并复位内部状态机。
 */
W25Q64_WriteResult W25Q64_Write(uint32_t addr, uint8_t *pBuf, uint16_t len);

/*
 * 上层等待超时并决定放弃本次写入时调用。
 * 把内部状态机复位到 IDLE，避免芯片一直报忙时下一次写入接着上一次的残留阶段。
 */
void W25Q64_WriteAbort(void);

/* 读取完成、Flash 忙和 SPI 错误分别返回不同状态，便于上层正确处理。 */
W25Q64_ReadResult W25Q64_Read(uint32_t addr, uint8_t *pBuf, uint16_t len);

#endif

