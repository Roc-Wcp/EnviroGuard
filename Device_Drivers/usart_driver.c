#include "usart_driver.h"
#include <string.h>

/*
 * 接收架构：DMA Circular + IDLE 事件 -> 字节环形缓冲区 -> 协议解析状态机
 *
 *   串口线 ──DMA1_Ch5(Circular)──> dma_rx_buf[64]
 *                                     │  RxEventCallback 按“绝对写位置”取新增字节
 *                                     ▼
 *                            ring_buf[128]（SPSC 无锁）
 *                                     │  主循环 usart_get_received_frame 逐字节消费
 *                                     ▼
 *                        RX_WAIT_HEAD -> CMD -> PAYLOAD -> CHECKSUM
 *
 * 生产端（中断）只写 write_index，消费端（主循环）只写 read_index，
 * 且各自只读对方写的那个索引，因此无需关中断即可保证数据安全。
 */
#define USART_DMA_RX_BUF_SIZE   64U

/* 字节环形缓冲区大小：必须是 2 的幂，并保留 1 个空槽区分“满”和“空”。 */
#define USART_RING_SIZE         128U
#define USART_RING_MASK         (USART_RING_SIZE - 1U)

/* 协议解析状态机状态。 */
typedef enum {
    RX_WAIT_HEAD = 0,
    RX_WAIT_CMD,
    RX_WAIT_PAYLOAD,
    RX_WAIT_CHECKSUM
} usart_rx_state_t;

typedef struct {
    UART_HandleTypeDef *huart;

    /* ---- DMA 侧，仅中断上下文访问 ---- */
    uint8_t dma_rx_buf[USART_DMA_RX_BUF_SIZE];
    uint16_t last_dma_pos;              /* 上次已搬运到的绝对写位置，范围 0..64 */

    /* ---- 字节环形缓冲区，中断与主循环共享 ---- */
    uint8_t ring_buf[USART_RING_SIZE];
    volatile uint16_t write_index;      /* 仅中断写，主循环读 */
    volatile uint16_t read_index;       /* 仅主循环写，中断读 */

    /* ---- 协议解析：仅主循环访问，无中断写竞态 ---- */
    uint8_t frame_buf[SET_THRESHOLD_FRAME_LEN];
    uint32_t frame_deadline;
    usart_rx_state_t parse_state;
    uint8_t parse_payload_len;
    volatile bool rx_error_pending;     /* 仅异常中断置位，主循环检测并复位解析状态 */

    /* ---- 诊断计数 ---- */
    volatile uint32_t dropped_bytes;
    volatile uint32_t frame_errors;
    volatile uint32_t receive_restart_errors;
} usart_rx_context_t;

static usart_rx_context_t usart_rx;

static uint8_t Frame_Check(uint8_t len, const uint8_t *frame_data)
{
    uint8_t frame_check = 0U;
    uint8_t i;

    for (i = 0U; i < len; i++)
    {
        frame_check = (uint8_t)(frame_check + frame_data[i]);
    }
    return frame_check;
}

/* 一次发送完整帧，线上字节及校验规则与原四次分段发送完全一致。 */
static HAL_StatusTypeDef usart_send_frame(UART_HandleTypeDef *huart,
                                          uint8_t command,
                                          const uint8_t *data,
                                          uint8_t data_len)
{
    uint8_t frame[SET_THRESHOLD_FRAME_LEN];

    if ((huart == NULL) || (data == NULL) || (data_len > THRESH_DATA_LEN))
    {
        return HAL_ERROR;
    }

    frame[0] = FRAME_HEAD;
    frame[1] = command;
    memcpy(&frame[2], data, data_len);
    frame[data_len + 2U] = Frame_Check(data_len, data);

    return HAL_UART_Transmit(huart, frame, (uint16_t)data_len + 3U,
                             USART_TX_TIMEOUT_MS);
}

HAL_StatusTypeDef usart_send_sensor_data(UART_HandleTypeDef *huart,
                                         const sensor_raw_t *sensor_data)
{
    uint8_t data_sensor[REPORT_DATA_LEN];

    if (sensor_data == NULL)
    {
        return HAL_ERROR;
    }

    /* 显式按协议的大端字节序组包，不直接发送结构体内存。 */
    data_sensor[0] = (uint8_t)(sensor_data->temp >> 8);
    data_sensor[1] = (uint8_t)(sensor_data->temp & 0xFFU);
    data_sensor[2] = (uint8_t)(sensor_data->humi >> 8);
    data_sensor[3] = (uint8_t)(sensor_data->humi & 0xFFU);
    data_sensor[4] = (uint8_t)(sensor_data->lux >> 8);
    data_sensor[5] = (uint8_t)(sensor_data->lux & 0xFFU);

    return usart_send_frame(huart, CMD_REPORT,
                            data_sensor, REPORT_DATA_LEN);
}

HAL_StatusTypeDef usart_send_ack(UART_HandleTypeDef *huart)
{
    uint8_t ack = ACK_OK;

    return usart_send_frame(huart, CMD_SET_ACK, &ack, ACK_DATA_LEN);
}

bool usart_parse_threshold_frame(const uint8_t *frame, uint8_t *threshold_data)
{
    if ((frame == NULL) || (threshold_data == NULL))
    {
        return false;
    }

    if ((frame[0] != FRAME_HEAD) ||
        (frame[1] != CMD_SET_THRESHOLD) ||
        (frame[SET_THRESHOLD_FRAME_LEN - 1U] !=
         Frame_Check(THRESH_DATA_LEN, &frame[2])))
    {
        return false;
    }

    memcpy(threshold_data, &frame[2], THRESH_DATA_LEN);
    return true;
}

/* ==========================================================================
 * 字节环形缓冲区：单生产者（中断）/ 单消费者（主循环）
 * ==========================================================================*/

/*
 * 中断上下文专用：把 len 个字节压入环形缓冲区。
 * 缓冲区满时丢弃当前字节及其后所有字节，绝不覆盖主循环尚未读走的数据。
 */
static void usart_ring_push(const uint8_t *data, uint16_t len)
{
    uint16_t write_index = usart_rx.write_index;
    uint16_t dropped = 0U;
    uint16_t i;

    for (i = 0U; i < len; i++)
    {
        uint16_t next_index = (uint16_t)((write_index + 1U) & USART_RING_MASK);

        if (next_index == usart_rx.read_index)
        {
            /* 缓冲区已满：剩余未写入字节一次性计入丢弃计数。 */
            dropped = (uint16_t)(len - i);
            break;
        }

        usart_rx.ring_buf[write_index] = data[i];
        write_index = next_index;
    }

    if (dropped != 0U)
    {
        usart_rx.dropped_bytes += (uint32_t)dropped;
    }

    /* 先保证数据真正写入内存，再发布写索引，主循环才能看到完整数据。 */
    __DMB();
    usart_rx.write_index = write_index;
}

/* 主循环上下文专用：取走 1 字节；缓冲区为空时返回 false。 */
static bool usart_ring_pop(uint8_t *byte)
{
    uint16_t read_index = usart_rx.read_index;

    if (read_index == usart_rx.write_index)
    {
        return false;
    }

    *byte = usart_rx.ring_buf[read_index];

    /* 先把数据读走，再释放槽位，中断才不会覆写正在读取的位置。 */
    __DMB();
    usart_rx.read_index = (uint16_t)((read_index + 1U) & USART_RING_MASK);
    return true;
}

/*
 * 把 DMA 缓冲区中 [last_dma_pos, dma_pos) 的新增字节搬进环形缓冲区。
 *
 * Circular 模式下 dma_pos 是 DMA 缓冲区的绝对写位置，HAL 库的语义为：
 *   IDLE 事件 dma_pos = RxXferSize - CNDTR（1..63）
 *   半传输   dma_pos = 32
 *   传输完成 dma_pos = 64
 * 因此分三种情况：
 *   dma_pos >  last_dma_pos：单段
 *   dma_pos <  last_dma_pos：尾部 + 头部两段（已经回绕）
 *   dma_pos == last_dma_pos：无新数据（同一位置可能被多种事件重复上报）
 */
static void usart_rx_ingest(uint16_t dma_pos)
{
    uint16_t last_pos = usart_rx.last_dma_pos;
    uint16_t pos = dma_pos;

    if (pos > USART_DMA_RX_BUF_SIZE)
    {
        pos = USART_DMA_RX_BUF_SIZE;
    }
    if (pos == last_pos)
    {
        return;
    }

    if (pos > last_pos)
    {
        usart_ring_push(&usart_rx.dma_rx_buf[last_pos],
                        (uint16_t)(pos - last_pos));
    }
    else
    {
        uint16_t tail_len = (uint16_t)(USART_DMA_RX_BUF_SIZE - last_pos);

        if (tail_len != 0U)
        {
            usart_ring_push(&usart_rx.dma_rx_buf[last_pos], tail_len);
        }
        if (pos != 0U)
        {
            usart_ring_push(&usart_rx.dma_rx_buf[0], pos);
        }
    }

    usart_rx.last_dma_pos = pos;
}

/* ==========================================================================
 * 字节流协议解析状态机（仅主循环访问；异常中断仅置位 rx_error_pending）
 * ==========================================================================*/

/* 丢弃当前半帧，回到等待帧头。 */
static void usart_parse_reset(void)
{
    usart_rx.parse_state = RX_WAIT_HEAD;
    usart_rx.parse_payload_len = 0U;
}

/* 帧内超时判断：有符号差值比较，兼容 HAL_GetTick 的 32 位回绕。 */
static bool usart_frame_timeout_expired(void)
{
    if (usart_rx.parse_state == RX_WAIT_HEAD)
    {
        return false;
    }

    return ((int32_t)(HAL_GetTick() - usart_rx.frame_deadline) >= 0);
}

/*
 * 喂入 1 字节；返回 true 表示刚拼出 1 帧长度与校验都正确的完整帧，
 * 15 字节内容存放在 usart_rx.frame_buf 中。
 */
static bool usart_parse_byte(uint8_t byte)
{
    bool frame_complete = false;

    switch (usart_rx.parse_state)
    {
    case RX_WAIT_HEAD:
        /* 只认帧头，其余字节全部丢弃。 */
        if (byte == FRAME_HEAD)
        {
            usart_rx.frame_buf[0] = byte;
            usart_rx.frame_deadline = HAL_GetTick() + USART_RX_FRAME_TIMEOUT_MS;
            usart_rx.parse_state = RX_WAIT_CMD;
        }
        break;

    case RX_WAIT_CMD:
        if (byte == CMD_SET_THRESHOLD)
        {
            usart_rx.frame_buf[1] = byte;
            usart_rx.parse_payload_len = 0U;
            usart_rx.parse_state = RX_WAIT_PAYLOAD;
        }
        else if (byte == FRAME_HEAD)
        {
            /* AA AA 02 ...：把它当作新的帧头，保持在等待命令字节。 */
            usart_rx.frame_buf[0] = byte;
            usart_rx.frame_deadline = HAL_GetTick() + USART_RX_FRAME_TIMEOUT_MS;
        }
        else
        {
            usart_parse_reset();
        }
        break;

    case RX_WAIT_PAYLOAD:
        usart_rx.frame_buf[2U + usart_rx.parse_payload_len] = byte;
        usart_rx.parse_payload_len++;
        if (usart_rx.parse_payload_len >= THRESH_DATA_LEN)
        {
            usart_rx.parse_state = RX_WAIT_CHECKSUM;
        }
        break;

    case RX_WAIT_CHECKSUM:
        if (byte == Frame_Check(THRESH_DATA_LEN, &usart_rx.frame_buf[2]))
        {
            usart_rx.frame_buf[SET_THRESHOLD_FRAME_LEN - 1U] = byte;
            usart_parse_reset();
            frame_complete = true;
        }
        else
        {
            /* 校验失败：整帧作废，并利用这个错误字节尝试重新同步。 */
            usart_rx.frame_errors++;
            if (byte == FRAME_HEAD)
            {
                usart_rx.frame_buf[0] = byte;
                usart_rx.parse_payload_len = 0U;
                usart_rx.frame_deadline = HAL_GetTick() + USART_RX_FRAME_TIMEOUT_MS;
                usart_rx.parse_state = RX_WAIT_CMD;
            }
            else
            {
                usart_parse_reset();
            }
        }
        break;

    default:
        usart_parse_reset();
        break;
    }

    return frame_complete;
}

/*
 * 启动 DMA Circular 接收。
 * 每次（重新）启动前必须把 last_dma_pos 归零：重启后 CNDTR 恢复为缓冲区
 * 长度，DMA 绝对写位置从 0 开始，二者必须同步，否则会算错新增字节数。
 */
static HAL_StatusTypeDef usart_start_receive(UART_HandleTypeDef *huart)
{
    usart_rx.last_dma_pos = 0U;

    return HAL_UARTEx_ReceiveToIdle_DMA(huart,
                                        usart_rx.dma_rx_buf,
                                        (uint16_t)USART_DMA_RX_BUF_SIZE);
}

HAL_StatusTypeDef usart_receive_init(UART_HandleTypeDef *huart)
{
    if (huart == NULL)
    {
        return HAL_ERROR;
    }

    usart_rx.huart = huart;
    usart_rx.write_index = 0U;
    usart_rx.read_index = 0U;
    usart_rx.dropped_bytes = 0U;
    usart_rx.frame_errors = 0U;
    usart_rx.receive_restart_errors = 0U;
    usart_rx.frame_deadline = 0U;
    usart_rx.rx_error_pending = false;
    usart_parse_reset();

    return usart_start_receive(huart);
}

bool usart_get_received_frame(UART_HandleTypeDef *huart, uint8_t *frame)
{
    uint8_t byte;

    if ((huart == NULL) || (frame == NULL) || (huart != usart_rx.huart))
    {
        return false;
    }

    /* 若串口发生过硬件接收异常，在主循环上下文安全复位半帧，避免与中断产生竞态。 */
    if (usart_rx.rx_error_pending)
    {
        usart_rx.rx_error_pending = false;
        usart_parse_reset();
    }

    /* 半帧超过 USART_RX_FRAME_TIMEOUT_MS 仍未收完，先作废再重新同步。 */
    if (usart_frame_timeout_expired())
    {
        usart_rx.frame_errors++;
        usart_parse_reset();
    }

    /* 一直取字节喂状态机，直到拼出一帧或缓冲区取空。 */
    while (usart_ring_pop(&byte))
    {
        if (usart_parse_byte(byte))
        {
            memcpy(frame, usart_rx.frame_buf, SET_THRESHOLD_FRAME_LEN);
            return true;
        }
    }

    return false;
}

/* 校验失败或帧内超时导致整帧作废的次数。 */
uint32_t usart_get_dropped_frame_count(void)
{
    return usart_rx.frame_errors;
}

uint32_t usart_get_receive_restart_error_count(void)
{
    return usart_rx.receive_restart_errors;
}

uint32_t usart_get_dropped_byte_count(void)
{
    return usart_rx.dropped_bytes;
}

/*
 * DMA 半传输 / 传输完成 / 串口 IDLE 三种事件都从这里上报。
 * Size 是 DMA 缓冲区的绝对写位置，由 usart_rx_ingest 换算成本次新增字节。
 *
 * Circular 模式下 DMA 一直在循环搬运，绝不能在这里重复调用
 * HAL_UARTEx_ReceiveToIdle_DMA()，否则会打断正在进行的搬运。
 * 本回调由 DMA1_Channel5 与 USART1 两个中断触发，二者抢占优先级相同（均为 0），
 * 不会互相嵌套，因此环形缓冲区的写侧天然是串行的。
 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    /* 多串口系统中，忽略不属于本接收上下文的 HAL 回调。 */
    if (huart != usart_rx.huart)
    {
        return;
    }

    usart_rx_ingest(Size);
}

/*
 * 溢出、帧错误、噪声错误后恢复接收。
 * DMA 模式下 HAL 已经把接收当作阻塞错误并自行 Abort（RxState 回到 READY），
 * 所以这里只需复位新增字节基准、丢弃不可信半帧，再重新启动 DMA。
 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart != usart_rx.huart)
    {
        return;
    }

    /* 仅置位复位标志交由主循环处理，避免中断与主循环并发修改解析状态机。 */
    usart_rx.rx_error_pending = true;

    /* 尽力清理：HAL 通常已自行 Abort，此时返回 HAL_ERROR，属正常情况。 */
    (void)HAL_UART_AbortReceive(huart);

    /* 立刻重启 DMA 接收，失败则记录诊断，等下一次异常再重试。 */
    if (usart_start_receive(huart) != HAL_OK)
    {
        usart_rx.receive_restart_errors++;
    }
}

