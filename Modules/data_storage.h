#ifndef DATA_STORAGE_H
#define DATA_STORAGE_H

#include "data_structure.h"
#include <stdbool.h>

/*
 * Flash 记录共20字节：魔数2 + 版本1 + 负载长度1 + 负载12 + CRC32 4。
 * CRC32 覆盖前16字节；多字节 CRC 按小端格式显式写入，与 MCU 内存布局无关。
 */
#define THRESHOLD_RECORD_SIZE  20U

/* 解析串口/Flash 的12字节负载，并检查三组上下限的范围及大小关系。 */
bool threshold_payload_decode(const uint8_t *payload, threshold_t *threshold);

/* 只有负载合法时才生成完整记录；record 至少应有 THRESHOLD_RECORD_SIZE 字节。 */
bool threshold_record_encode(const uint8_t *payload, uint8_t *record);

/*
 * 校验记录的魔数、版本、长度、CRC32 和阈值语义。
 * 成功时输出阈值；payload 非 NULL 时同时返回原始12字节，供串口回读使用。
 * 任一检查失败都不会修改调用者的输出对象。
 */
bool threshold_record_decode(const uint8_t *record,
                             uint8_t *payload,
                             threshold_t *threshold);

#endif
