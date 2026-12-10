#include "scheduler.h"

#include "stm32f1xx_hal.h"
#include "app_sensor.h"
#include "app_OLED.h"
#include "app_ctrl.h"
#include "usart_driver.h"
#include "data_storage.h"
#include "spi_driver.h"
#include <stdbool.h>
#include <stddef.h>

extern UART_HandleTypeDef huart1;

#define SENSOR_SAMPLE_INTERVAL_MS  500U
#define THRESH_STORAGE_ADDR        0x00U

/*
 * 单次 Flash 事务（读 / 擦除 / 编程）的最长等待时间。
 * 超过后放弃本次事务并放开串口命令通道，防止芯片一直报忙时参数设置功能永久失效。
 */
#define THRESHOLD_FLASH_RETRY_MS   2000U

typedef struct {
    uint32_t start_sensor;
    bool sensor_due;
    bool sensor_read_pending;
    bool startup_read_pending;
    bool parameter_write_pending;
    bool parameter_reload_pending;
    bool flash_wait_active;
    uint32_t flash_wait_deadline;
    threshold_t threshold;
    uint8_t rx_frame[SET_THRESHOLD_FRAME_LEN];
    uint8_t threshold_payload[THRESH_DATA_LEN];
    uint8_t flash_record[THRESHOLD_RECORD_SIZE];
    scheduler_diagnostics_t diagnostics;
} scheduler_state_t;

static scheduler_state_t scheduler_state = {
    .sensor_due = true,
    .startup_read_pending = true,
    .threshold = {
        .temp_high = 80.0f,
        .temp_low = 18.0f,
        .humi_high = 50.0f,
        .humi_low = 40.0f,
        .lux_low = 500.0f,
        .lux_high = 600.0f
    }
};

static void scheduler_record_hal_error(HAL_StatusTypeDef status,
                                       uint32_t *error_counter)
{
    if (status != HAL_OK)
    {
        (*error_counter)++;
    }
}

/*
 * Flash 事务的两个阻塞来源（芯片 BUSY 位、SPI 通信失败）都可能永远不结束：
 * W25Q64 未焊接或 MISO 悬空时状态寄存器读回 0xFF，BUSY 位恒为 1。
 * 这里为“等待 Flash”统一加上限，超时由调用者放弃本次事务，避免
 * startup_read_pending / parameter_write_pending / parameter_reload_pending
 * 永久为真而把串口命令通道一起锁死。
 */
static bool scheduler_flash_wait_expired(void)
{
    if (!scheduler_state.flash_wait_active)
    {
        scheduler_state.flash_wait_active = true;
        scheduler_state.flash_wait_deadline =
            HAL_GetTick() + THRESHOLD_FLASH_RETRY_MS;
        return false;
    }

    return ((int32_t)(HAL_GetTick() - scheduler_state.flash_wait_deadline) >= 0);
}

/* 一次 Flash 事务结束（成功、失败或超时）后复位计时，下一次事务重新计时。 */
static void scheduler_flash_wait_reset(void)
{
    scheduler_state.flash_wait_active = false;
}

void scheduler_init(void)
{
    scheduler_state.start_sensor = HAL_GetTick();

    app_oled_init();
    scheduler_record_hal_error(app_sensor_init(),
                               &scheduler_state.diagnostics.sensor_io_errors);
    scheduler_record_hal_error(CTRL_Init(),
                               &scheduler_state.diagnostics.control_io_errors);
    scheduler_record_hal_error(usart_receive_init(&huart1),
                               &scheduler_state.diagnostics.uart_io_errors);
}

void scheduler_get_diagnostics(scheduler_diagnostics_t *diagnostics)
{
    if (diagnostics == NULL)
    {
        return;
    }

    *diagnostics = scheduler_state.diagnostics;
    diagnostics->uart_dropped_frames = usart_get_dropped_frame_count();
    diagnostics->uart_receive_restart_errors =
        usart_get_receive_restart_error_count();
}

/*
 * 返回 true 表示本次 Flash 读取流程已结束（包括记录无效）；
 * 返回 false 表示 Flash 忙或 SPI 失败，需要稍后重试。
 */
static bool scheduler_reload_threshold(void)
{
    W25Q64_ReadResult read_result;
    HAL_StatusTypeDef uart_status;

    read_result = W25Q64_Read(THRESH_STORAGE_ADDR,
                              scheduler_state.flash_record,
                              THRESHOLD_RECORD_SIZE);
    if (read_result == W25Q64_READ_BUSY)
    {
        return false;
    }
    if (read_result == W25Q64_READ_ERROR)
    {
        scheduler_state.diagnostics.flash_io_errors++;
        return false;
    }

    if (!threshold_record_decode(scheduler_state.flash_record,
                                 scheduler_state.threshold_payload,
                                 &scheduler_state.threshold))
    {
        /* CRC、版本或语义无效时保留原有阈值，不回传不可信负载。 */
        scheduler_state.diagnostics.flash_validation_errors++;
        return true;
    }

    uart_status = HAL_UART_Transmit(&huart1,
                                    scheduler_state.threshold_payload,
                                    THRESH_DATA_LEN,
                                    USART_TX_TIMEOUT_MS);
    scheduler_record_hal_error(uart_status,
                               &scheduler_state.diagnostics.uart_io_errors);
    return true;
}

static void scheduler_update_oled(void)
{
    HAL_StatusTypeDef status = app_oled_update();

    if ((status != HAL_OK) && (status != HAL_BUSY))
    {
        scheduler_state.diagnostics.display_io_errors++;
    }
}

static void scheduler_update_sensor(void)
{
    env_data_t sensor_data;
    sensor_raw_t raw_data;
    HAL_StatusTypeDef status;
    uint32_t now = HAL_GetTick();

    if ((now - scheduler_state.start_sensor) >= SENSOR_SAMPLE_INTERVAL_MS)
    {
        scheduler_state.sensor_due = true;
    }

    if (scheduler_state.sensor_due && !scheduler_state.sensor_read_pending)
    {
        scheduler_state.sensor_due = false;
        scheduler_state.sensor_read_pending = true;
    }
    if (!scheduler_state.sensor_read_pending)
    {
        return;
    }

    status = app_sensor_get_data(&sensor_data, &raw_data);
    if (status == HAL_BUSY)
    {
        /* 转换等待期间直接返回，主循环继续处理 UART、Flash 和 OLED。 */
        return;
    }

    if (status == HAL_OK)
    {
        CTRL(&sensor_data, &scheduler_state.threshold);

        status = app_oled_show_data(&sensor_data);
        if ((status != HAL_OK) && (status != HAL_BUSY))
        {
            scheduler_state.diagnostics.display_io_errors++;
        }

        scheduler_record_hal_error(usart_send_sensor_data(&huart1, &raw_data),
                                   &scheduler_state.diagnostics.uart_io_errors);
    }
    else
    {
        scheduler_state.diagnostics.sensor_io_errors++;
    }

    /* 无论成功或失败都结束本次请求，500 ms 后再尝试下一次采集。 */
    scheduler_state.sensor_read_pending = false;
    scheduler_state.start_sensor = HAL_GetTick();
}

static void scheduler_process_uart(void)
{
    if (scheduler_state.startup_read_pending ||
        scheduler_state.parameter_write_pending ||
        scheduler_state.parameter_reload_pending ||
        !usart_get_received_frame(&huart1, scheduler_state.rx_frame))
    {
        return;
    }

    if (!usart_parse_threshold_frame(scheduler_state.rx_frame,
                                     scheduler_state.threshold_payload))
    {
        scheduler_state.diagnostics.uart_frame_errors++;
        return;
    }

    /* 先验证并生成带 CRC 的记录，再 ACK 和启动 Flash 写入。 */
    if (!threshold_record_encode(scheduler_state.threshold_payload,
                                 scheduler_state.flash_record))
    {
        scheduler_state.diagnostics.flash_validation_errors++;
        return;
    }

    scheduler_record_hal_error(usart_send_ack(&huart1),
                               &scheduler_state.diagnostics.uart_io_errors);
    scheduler_state.parameter_write_pending = true;
}

void scheduler(void)
{
    scheduler_update_oled();

    if (scheduler_state.startup_read_pending)
    {
        if (scheduler_reload_threshold())
        {
            scheduler_state.startup_read_pending = false;
            scheduler_flash_wait_reset();
        }
        else if (scheduler_flash_wait_expired())
        {
            /* Flash 长时间忙或通信失败：放弃上电回读，用默认阈值继续运行。 */
            scheduler_state.diagnostics.flash_io_errors++;
            scheduler_state.startup_read_pending = false;
            scheduler_flash_wait_reset();
        }
    }

    scheduler_update_sensor();
    scheduler_process_uart();

    if (scheduler_state.parameter_write_pending)
    {
        W25Q64_WriteResult write_result =
            W25Q64_Write(THRESH_STORAGE_ADDR,
                         scheduler_state.flash_record,
                         THRESHOLD_RECORD_SIZE);

        if (write_result == W25Q64_WRITE_COMPLETE)
        {
            scheduler_state.parameter_write_pending = false;
            scheduler_state.parameter_reload_pending = true;
            /* 写入已结束，回读单独计时。 */
            scheduler_flash_wait_reset();
        }
        else if (write_result == W25Q64_WRITE_ERROR)
        {
            /* 保留 RAM 中的旧阈值，中止本次写入，等待上位机重新下发。 */
            scheduler_state.diagnostics.flash_io_errors++;
            scheduler_state.parameter_write_pending = false;
            scheduler_flash_wait_reset();
        }
        else if (scheduler_flash_wait_expired())
        {
            /* 芯片一直报忙：放弃本次写入并复位驱动状态机，恢复串口命令处理。 */
            scheduler_state.diagnostics.flash_io_errors++;
            scheduler_state.parameter_write_pending = false;
            W25Q64_WriteAbort();
            scheduler_flash_wait_reset();
        }
    }
    else if (scheduler_state.parameter_reload_pending)
    {
        if (scheduler_reload_threshold())
        {
            scheduler_state.parameter_reload_pending = false;
            scheduler_flash_wait_reset();
        }
        else if (scheduler_flash_wait_expired())
        {
            /* 回读失败不影响新阈值已经生效，放弃回读并恢复串口命令处理。 */
            scheduler_state.diagnostics.flash_io_errors++;
            scheduler_state.parameter_reload_pending = false;
            scheduler_flash_wait_reset();
        }
    }
    else
    {
        scheduler_flash_wait_reset();
    }
}

