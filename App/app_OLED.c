#include "app_OLED.h"
#include <stdbool.h>

#define APP_OLED_POWER_ON_DELAY_MS  100U
#define APP_OLED_RETRY_DELAY_MS     1000U

typedef struct {
    bool ready;
    uint32_t next_attempt;
} app_oled_context_t;

static app_oled_context_t oled_context;

static bool app_oled_time_reached(uint32_t deadline)
{
    return ((int32_t)(HAL_GetTick() - deadline) >= 0);
}

void app_oled_init(void)
{
    /* 只记录时间，不执行空循环或 HAL_Delay，其他任务可继续运行。 */
    oled_context.ready = false;
    oled_context.next_attempt = HAL_GetTick() + APP_OLED_POWER_ON_DELAY_MS;
}

HAL_StatusTypeDef app_oled_update(void)
{
    HAL_StatusTypeDef status;

    if (oled_context.ready)
    {
        return HAL_OK;
    }
    if (!app_oled_time_reached(oled_context.next_attempt))
    {
        return HAL_BUSY;
    }

    status = OLED_Init();
    if (status != HAL_OK)
    {
        oled_context.next_attempt = HAL_GetTick() + APP_OLED_RETRY_DELAY_MS;
        return status;
    }

    oled_context.ready = true;
    return HAL_OK;
}

static HAL_StatusTypeDef app_oled_show_error(HAL_StatusTypeDef status)
{
    oled_context.ready = false;
    oled_context.next_attempt = HAL_GetTick() + APP_OLED_RETRY_DELAY_MS;
    return status;
}

#define APP_OLED_CHECK(expression)                       \
    do                                                   \
    {                                                    \
        HAL_StatusTypeDef status = (expression);          \
        if (status != HAL_OK)                            \
        {                                                \
            return app_oled_show_error(status);           \
        }                                                \
    } while (0)

HAL_StatusTypeDef app_oled_show_data(const env_data_t *oled_data)
{
    int32_t temp_tenths;
    int16_t temp_int;
    uint8_t temp_dec;
    uint16_t hum_tenths;
    uint16_t hum_int;
    uint8_t hum_dec;
    uint16_t lux_int;
    bool temp_negative;

    if (oled_data == NULL)
    {
        return HAL_ERROR;
    }
    if (!oled_context.ready)
    {
        return HAL_BUSY;
    }

    /*
     * 先把工程量整体换成“十分位”整数再拆分：
     *   1) 负温度的小数部分若直接转成无符号数属于未定义行为，ARM 库会返回 0，
     *      导致 -5.3 ℃ 显示成 -5.0 ℃；
     *   2) 分离整数/小数再四舍五入，遇到 .95 以上时会丢掉进位（25.99 显示成 25.0）。
     * 统一在整数域处理可以同时解决这两个问题。
     */
    temp_negative = (oled_data->temp < 0.0f);
    temp_tenths = (int32_t)((oled_data->temp * 10.0f) +
                            (temp_negative ? -0.5f : 0.5f));
    temp_int = (int16_t)(temp_tenths / 10);
    temp_dec = (uint8_t)((temp_tenths < 0) ? -(temp_tenths % 10)
                                           : (temp_tenths % 10));

    /* 湿度恒为 0~100 %RH，十分位换算后最大 1000，用无符号数即可。 */
    hum_tenths = (uint16_t)((oled_data->humi * 10.0f) + 0.5f);
    hum_int = (uint16_t)(hum_tenths / 10U);
    hum_dec = (uint8_t)(hum_tenths % 10U);

    lux_int = (uint16_t)(oled_data->lux + 0.5f);

    APP_OLED_CHECK(OLED_ShowString(1, 1, "T:"));
    if (temp_negative && (temp_int == 0))
    {
        /* -0.x 时 OLED_ShowSignedNum 会画成 +0.x，这里单独给出负号。 */
        APP_OLED_CHECK(OLED_ShowChar(1, 3, '-'));
        APP_OLED_CHECK(OLED_ShowNum(1, 4, 0U, 1U));
    }
    else
    {
        APP_OLED_CHECK(OLED_ShowSignedNum(1, 3, temp_int, 2));
    }
    APP_OLED_CHECK(OLED_ShowChar(1, 6, '.'));
    APP_OLED_CHECK(OLED_ShowNum(1, 7, temp_dec, 1));
    APP_OLED_CHECK(OLED_ShowString(1, 9, "C"));

    APP_OLED_CHECK(OLED_ShowString(2, 1, "H:"));
    APP_OLED_CHECK(OLED_ShowNum(2, 3, hum_int, 3));
    APP_OLED_CHECK(OLED_ShowChar(2, 6, '.'));
    APP_OLED_CHECK(OLED_ShowNum(2, 7, hum_dec, 1));
    APP_OLED_CHECK(OLED_ShowString(2, 9, "%"));

    APP_OLED_CHECK(OLED_ShowString(3, 1, "L:"));
    APP_OLED_CHECK(OLED_ShowNum(3, 3, lux_int, 5));
    APP_OLED_CHECK(OLED_ShowString(3, 9, "lx"));
    return HAL_OK;
}

