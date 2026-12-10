#include "data_storage.h"
#include <string.h>

#define RECORD_MAGIC_0          0x45U  /* 'E'：EnviroGuard */
#define RECORD_MAGIC_1          0x47U  /* 'G' */
#define RECORD_VERSION          1U
#define RECORD_VERSION_OFFSET   2U
#define RECORD_LENGTH_OFFSET    3U
#define RECORD_PAYLOAD_OFFSET   4U
#define RECORD_CRC_OFFSET       16U
#define RECORD_CRC_COVERED_LEN  RECORD_CRC_OFFSET

/* 标准 CRC-32/ISO-HDLC，反射多项式为0xEDB88320。 */
static uint32_t threshold_crc32(const uint8_t *data, uint16_t length)
{
    uint32_t crc = 0xFFFFFFFFU;
    uint16_t i;
    uint8_t bit;

    for (i = 0U; i < length; i++)
    {
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 1U) != 0U)
            {
                crc = (crc >> 1) ^ 0xEDB88320U;
            }
            else
            {
                crc >>= 1;
            }
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

static uint16_t read_u16_be(const uint8_t *data)
{
    return ((uint16_t)data[0] << 8) | data[1];
}

static uint32_t read_u32_le(const uint8_t *data)
{
    return (uint32_t)data[0] |
           ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) |
           ((uint32_t)data[3] << 24);
}

static void write_u32_le(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)(value & 0xFFU);
    data[1] = (uint8_t)((value >> 8) & 0xFFU);
    data[2] = (uint8_t)((value >> 16) & 0xFFU);
    data[3] = (uint8_t)((value >> 24) & 0xFFU);
}

static bool threshold_values_are_valid(const threshold_t *threshold)
{
    if ((threshold->temp_low < -45.0f) || (threshold->temp_high > 130.0f) ||
        (threshold->humi_low < 0.0f) || (threshold->humi_high > 100.0f) ||
        (threshold->lux_low < 0.0f) || (threshold->lux_high > 54612.5f))
    {
        return false;
    }

    /* 回差控制要求上限严格大于下限，相等和反序都拒绝。 */
    return (threshold->temp_high > threshold->temp_low) &&
           (threshold->humi_high > threshold->humi_low) &&
           (threshold->lux_high > threshold->lux_low);
}

bool threshold_payload_decode(const uint8_t *payload, threshold_t *threshold)
{
    threshold_t parsed;

    if ((payload == NULL) || (threshold == NULL))
    {
        return false;
    }

    parsed.temp_high = -45.0f + 175.0f * (float)read_u16_be(&payload[0]) / 65535.0f;
    parsed.temp_low = -45.0f + 175.0f * (float)read_u16_be(&payload[2]) / 65535.0f;
    parsed.humi_high = 100.0f * (float)read_u16_be(&payload[4]) / 65535.0f;
    parsed.humi_low = 100.0f * (float)read_u16_be(&payload[6]) / 65535.0f;
    parsed.lux_high = (float)read_u16_be(&payload[8]) / 1.2f;
    parsed.lux_low = (float)read_u16_be(&payload[10]) / 1.2f;

    if (!threshold_values_are_valid(&parsed))
    {
        return false;
    }

    *threshold = parsed;
    return true;
}

bool threshold_record_encode(const uint8_t *payload, uint8_t *record)
{
    uint8_t encoded[THRESHOLD_RECORD_SIZE];
    threshold_t validated;
    uint32_t crc;

    if ((payload == NULL) || (record == NULL) ||
        !threshold_payload_decode(payload, &validated))
    {
        return false;
    }

    encoded[0] = RECORD_MAGIC_0;
    encoded[1] = RECORD_MAGIC_1;
    encoded[RECORD_VERSION_OFFSET] = RECORD_VERSION;
    encoded[RECORD_LENGTH_OFFSET] = THRESH_DATA_LEN;
    memcpy(&encoded[RECORD_PAYLOAD_OFFSET], payload, THRESH_DATA_LEN);

    crc = threshold_crc32(encoded, RECORD_CRC_COVERED_LEN);
    write_u32_le(&encoded[RECORD_CRC_OFFSET], crc);
    memcpy(record, encoded, THRESHOLD_RECORD_SIZE);
    return true;
}

bool threshold_record_decode(const uint8_t *record,
                             uint8_t *payload,
                             threshold_t *threshold)
{
    threshold_t parsed;
    uint32_t stored_crc;
    uint32_t calculated_crc;

    if ((record == NULL) || (threshold == NULL))
    {
        return false;
    }

    if ((record[0] != RECORD_MAGIC_0) || (record[1] != RECORD_MAGIC_1) ||
        (record[RECORD_VERSION_OFFSET] != RECORD_VERSION) ||
        (record[RECORD_LENGTH_OFFSET] != THRESH_DATA_LEN))
    {
        return false;
    }

    stored_crc = read_u32_le(&record[RECORD_CRC_OFFSET]);
    calculated_crc = threshold_crc32(record, RECORD_CRC_COVERED_LEN);
    if (stored_crc != calculated_crc)
    {
        return false;
    }

    if (!threshold_payload_decode(&record[RECORD_PAYLOAD_OFFSET], &parsed))
    {
        return false;
    }

    if (payload != NULL)
    {
        memcpy(payload, &record[RECORD_PAYLOAD_OFFSET], THRESH_DATA_LEN);
    }
    *threshold = parsed;
    return true;
}
