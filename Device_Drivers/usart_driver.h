#ifndef USART_DRIVER_H
#define USART_DRIVER_H

#include "stm32f1xx_hal.h"
#include "data_structure.h"
#include <stdbool.h>
#include <stdint.h>

#define USART_TX_TIMEOUT_MS        50U

/*
 * 帧内超时：从收到帧头开始计时，超过该时间仍未收完一整帧就丢弃半帧并重新
 * 同步，避免断包把后续所有帧永久卡在解析状态机里。
 */
#define USART_RX_FRAME_TIMEOUT_MS  100U

HAL_StatusTypeDef usart_send_sensor_data(UART_HandleTypeDef *huart,
                                         const sensor_raw_t *sensor_data);
HAL_StatusTypeDef usart_send_ack(UART_HandleTypeDef *huart);

/* 只校验并提取完整帧，是否发送 ACK 由业务层在参数校验通过后决定。 */
bool usart_parse_threshold_frame(const uint8_t *frame, uint8_t *threshold_data);

/*
 * 启动 DMA Circular + IDLE 接收。
 * 只需在初始化时或接收异常后调用；正常运行期间 DMA 持续循环搬运，
 * 不要在 RxEvent 回调中重复启动。
 */
HAL_StatusTypeDef usart_receive_init(UART_HandleTypeDef *huart);

/*
 * 主循环反复调用：把字节环形缓冲区中已收到的字节喂给协议解析状态机。
 * 返回 true 表示取到一帧完整且校验正确的 SET_THRESHOLD 帧（15 字节）。
 */
bool usart_get_received_frame(UART_HandleTypeDef *huart, uint8_t *frame);

/* 被丢弃的帧数：校验失败或帧内超时导致整帧作废。 */
uint32_t usart_get_dropped_frame_count(void);

/* DMA 接收重启失败次数。 */
uint32_t usart_get_receive_restart_error_count(void);

/* 因字节环形缓冲区写满而被丢弃的字节数。 */
uint32_t usart_get_dropped_byte_count(void);

#endif
