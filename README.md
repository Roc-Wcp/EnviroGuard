# EnviroGuard — 基于 STM32F103 的环境监测与闭环控制系统

EnviroGuard 是一款基于 **STM32F103C8T6（ARM Cortex-M3）** 开发的嵌入式环境监测与执行控制固件，集成了多传感器数据采集、滑动平均滤波、回差多档闭环控制、OLED 实时显示、上位机自定义二进制协议通信（DMA + IDLE + 无锁环形队列 + 状态机）以及 W25Q64 掉电可靠参数存储。

---

## 一、系统架构

项目采用 **硬件抽象 / 设备驱动层（Device_Drivers） → 算法与业务模块层（Modules） → 应用调度层（App）** 三层解耦架构，各模块通过私有上下文结构体封装状态，消除全局变量耦合，主循环全程无 `HAL_Delay` 阻塞。

```mermaid
flowchart TD
    subgraph App["应用调度层 (App)"]
        SCH["scheduler.c<br/>非阻塞周期调度 + 诊断计数"]
        AS["app_sensor.c<br/>非阻塞采集状态机"]
        AC["app_ctrl.c<br/>执行器调度"]
        AO["app_OLED.c<br/>非阻塞上电与显示"]
    end

    subgraph Modules["功能模块层 (Modules)"]
        DF["data_filter.c<br/>滑动平均滤波"]
        CL["ctrl_logic.c<br/>回差控制策略"]
        DS["data_storage.c<br/>Magic + Version + CRC32 编解码"]
    end

    subgraph Drivers["设备驱动层 (Device_Drivers)"]
        SHT["sht30_driver.c<br/>I2C1"]
        BH["bh1750_driver.c<br/>I2C1"]
        OLED["OLED.c<br/>I2C1"]
        SPI["spi_driver.c<br/>SPI1 W25Q64 四阶段状态机"]
        UART["usart_driver.c<br/>DMA Circular + IDLE + SPSC RingBuffer + FSM"]
        CTRL["ctrl.c<br/>TIM2 PWM + GPIO"]
    end

    SCH --> AS & AC & AO & UART & SPI & DS
    AS --> SHT & BH & DF
    AC --> CL & CTRL
    AO --> OLED
```

### 串口异步接收数据流

```mermaid
flowchart LR
    RX["USART1 RX<br/>115200 8N1"] -->|"DMA1_Ch5 Circular"| DMA["dma_rx_buf[64]<br/>HT / TC / IDLE 绝对偏移"]
    DMA -->|"usart_rx_ingest<br/>处理回绕两段拷贝"| RB["ring_buf[128]<br/>SPSC 无锁 + volatile + __DMB"]
    RB -->|"主循环逐字节消费"| FSM["4 状态解析状态机<br/>HEAD → CMD → PAYLOAD → CHECKSUM<br/>含 100ms 帧内超时"]
    FSM -->|"合法 15B 帧"| APP["scheduler_process_uart<br/>参数校验 → ACK → W25Q64 落盘"]
```

---

## 二、核心技术亮点

1. **全链路非阻塞状态机调度**
   * 将 BH1750（180 ms）和 SHT30（20 ms）的转换等待、OLED 上电与断线重连、W25Q64 扇区擦除与页编程全部改造为基于 `HAL_GetTick()` 的非阻塞状态机。
   * 统一使用 `(int32_t)(HAL_GetTick() - deadline) >= 0` 进行超时判断，正确处理 32 位时间戳回绕。
2. **工业级串口接收架构（DMA + IDLE + SPSC RingBuffer + FSM）**
   * 采用 `USART1_RX` Circular DMA 配合 `HAL_UARTEx_ReceiveToIdle_DMA`，基于绝对偏移量 `Size` 兼容 HT / TC / IDLE 三种事件及缓冲区回绕。
   * 中断与主循环通过 **SPSC（单生产者/单消费者）无锁环形缓冲区** 交互，结合 `volatile` 与 `__DMB()` 内存屏障保证内存可见性与零竞态；`USART1_IRQn` 与 `DMA1_Channel5_IRQn` 同抢占优先级确保写侧串行。
   * 字节流协议解析状态机支持抗前导垃圾字节、假帧头重同步（如 `AA AA 02 ...`）、连续粘包拆包、100 ms 帧内超时复位，以及 `HAL_UART_ErrorCallback` 异常自恢复（通过 `rx_error_pending` 标志交由主循环安全复位状态机）。
3. **W25Q64 掉电可靠参数存储与防死锁保护**
   * 设计 20 字节自描述存储记录：`Magic('E','G') + Version(1B) + Length(1B) + Payload(12B) + CRC-32/ISO-HDLC(4B)`，采用显式大小端序列化，并对上下限物理范围及 `high > low` 语义做五重校验，防止异常掉电污染参数。
   * SPI 驱动实现 `IDLE → ERASING → PROGRAMMING → WAIT_PROGRAM` 四阶段非阻塞写入状态机，以芯片状态寄存器 BUSY 位判定完成；上层增加 2 s 事务超时保护与 `W25Q64_WriteAbort()`，防止 Flash 故障时锁死串口配置通道。
4. **滤波、闭环控制与系统可观测性**
   * 基于循环队列实现滑动平均滤波；针对温度（PWM 三档调速）、湿度（蜂鸣器报警）、光照（照明控制）实现回差控制算法，避免阈值附近频繁抖动。
   * 维护 9 项系统诊断计数器（传感器/显示/控制/串口/Flash 各类 I/O 与帧错误统计），便于现场故障排查。

---

## 三、硬件连接与资源占用

### 硬件引脚分配（STM32F103C8T6 @ 72 MHz）

| 外设 / 功能 | 接口 | 引脚 | 说明 |
| :--- | :--- | :--- | :--- |
| SHT30 / BH1750 / OLED | I2C1 (100 kHz) | `PB6` (SCL), `PB7` (SDA) | 三设备共挂 I2C1 总线 |
| W25Q64 NOR Flash | SPI1 (18 MHz, Mode 0) | `PA5`(SCK), `PA6`(MISO), `PA7`(MOSI), `PA4`(CS) | 软件控制片选，保存阈值参数 |
| 上位机通信 | USART1 + DMA1_Ch5 | `PA9`(TX), `PA10`(RX) | 115200 8N1，Circular DMA 接收 |
| 调速风扇 | TIM2_CH2 PWM (2 kHz) | `PA1` | 20% / 50% / 80% 三档占空比 |
| 蜂鸣器 / 照明灯 | GPIO Output | `PA2`(Buzzer), `PA3`(Light) | 蜂鸣器低有效，照明灯高有效 |

### 编译资源占用（Keil MDK-ARM V5 / ARMCC V5.06）

* **Flash（ROM）**：`25.38 KB / 64 KB`（`Code=23978 B, RO=1854 B, RW=152 B`，约 39.7%）
* **SRAM（RAM）**：`2.48 KB / 20 KB`（`RW=152 B, ZI=2384 B`，约 12.4%）
* **编译结果**：`0 Error(s), 0 Warning(s)`

---

## 四、串口通信协议与实机验证

帧格式：`0xAA (帧头)` + `CMD (1B)` + `DATA (NB)` + `CHECKSUM (1B，DATA 累加和低 8 位)`，多字节数据采用**大端序**。

| 指令码 | 方向 | 数据长度 | 说明 |
| :--- | :--- | :--- | :--- |
| `0x01` | MCU → 上位机 | 6 B | 500 ms 周期上报（温度 2B + 湿度 2B + 光照 2B 原始码值） |
| `0x02` | 上位机 → MCU | 12 B | 下发 6 组上下限阈值（温高/温低/湿高/湿低/光高/光低） |
| `0x03` | MCU → 上位机 | 1 B | 阈值设置应答（`0x00` 表示校验通过并接收） |

**已完成实机串口验证用例**：
* 正常单帧下发、ACK 应答、W25Q64 落盘与断电重启参数恢复；
* 前导垃圾字节 + 假帧头（`11 22 AA 99 AA AA 02 ...`）自动过滤与重同步；
* 连续两帧 30 字节粘包一次性下发，在 Flash 擦写背压下完整缓冲并依次生效。

---

## 五、后续演进方向

* 移植至 **FreeRTOS**：拆分为采集、控制、显示、通信多任务，使用 **Mutex** 保护共享 I2C1 总线、**Queue** 解耦任务通信；
* 引入 **IWDG 独立看门狗**、**I2C 9-SCL 脉冲总线死锁恢复** 与 **SHT30 CRC-8 校验**；
* OLED 引入 1 KB 显存缓冲并改用 I2C 批量/DMA 刷新，进一步降低主循环负载。
111
