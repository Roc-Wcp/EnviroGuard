#ifndef DATA_STRUCTURE_H
#define DATA_STRUCTURE_H

#include <stdint.h>

/*
 * 串口协议：帧头 + 指令码 + 数据区 + 校验码。
 * 校验码为数据区所有字节累加后的低 8 位，多字节数据按高字节在前传输。
 */
#define FRAME_HEAD          0xAAu

#define CMD_REPORT          0x01u   /* 上行：上报环境数据 */
#define CMD_SET_THRESHOLD   0x02u   /* 下行：设置阈值     */
#define CMD_SET_ACK         0x03u   /* 上行：设置应答     */

#define REPORT_DATA_LEN     6u      /* 温2 + 湿2 + 光2 */
#define THRESH_DATA_LEN     12u     /* 六组阈值，每组2字节 */
#define ACK_DATA_LEN        1u

/* 设置阈值帧总长度：1字节帧头 + 1字节命令 + 12字节数据 + 1字节校验。 */
#define SET_THRESHOLD_FRAME_LEN  (THRESH_DATA_LEN + 3u)

#define ACK_OK              0x00u

/* 滤波后的工程量，在采集、控制、显示各层之间统一使用该类型。 */
typedef struct {
    float temp;                 /* 温度，单位：℃ */
    float humi;                 /* 湿度，单位：%RH */
    float lux;                  /* 光照，单位：lx */
} env_data_t;

/*
 * 传感器原始码值。
 * 保留原始码值是为了维持原串口上报协议；结构体本身不规定字节序，
 * 由串口模块显式拆成高、低字节，避免直接发送内存造成对齐/字节序问题。
 */
typedef struct {
    uint16_t temp;
    uint16_t humi;
    uint16_t lux;
} sensor_raw_t;

/* 系统全部阈值由一个对象统一拥有，不再拆成六个可任意 extern 的全局变量。 */
typedef struct {
    float temp_high;            /* 温度上限，单位：℃ */
    float temp_low;             /* 温度下限，单位：℃ */
    float humi_high;            /* 湿度上限，单位：%RH */
    float humi_low;             /* 湿度下限，单位：%RH */
    float lux_low;              /* 光照下限，单位：lx */
    float lux_high;             /* 光照上限，单位：lx */
} threshold_t;

#endif
