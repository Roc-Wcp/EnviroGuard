#include "OLED.h"
#include "OLED_Font.h"

extern I2C_HandleTypeDef hi2c1;

/* 任一步骤失败立即返回，避免后续函数继续覆盖真实的首次错误。 */
#define OLED_CHECK(expression)             \
    do                                     \
    {                                      \
        HAL_StatusTypeDef status = (expression); \
        if (status != HAL_OK)              \
        {                                  \
            return status;                 \
        }                                  \
    } while (0)

static HAL_StatusTypeDef OLED_WriteCommand(uint8_t command)
{
    uint8_t write_command[2] = {0x00U, command};

    return HAL_I2C_Master_Transmit(&hi2c1, OLED_SLAVE_ADDR,
                                   write_command, 2U, OLED_I2C_TIMEOUT_MS);
}

static HAL_StatusTypeDef OLED_WriteData(uint8_t data)
{
    uint8_t write_data[2] = {0x40U, data};

    return HAL_I2C_Master_Transmit(&hi2c1, OLED_SLAVE_ADDR,
                                   write_data, 2U, OLED_I2C_TIMEOUT_MS);
}

static HAL_StatusTypeDef OLED_SetCursor(uint8_t y, uint8_t x)
{
    OLED_CHECK(OLED_WriteCommand((uint8_t)(0xB0U | y)));
    OLED_CHECK(OLED_WriteCommand((uint8_t)(0x10U | ((x & 0xF0U) >> 4))));
    OLED_CHECK(OLED_WriteCommand((uint8_t)(x & 0x0FU)));
    return HAL_OK;
}

HAL_StatusTypeDef OLED_Clear(void)
{
    uint8_t i;
    uint8_t j;

    for (j = 0U; j < 8U; j++)
    {
        OLED_CHECK(OLED_SetCursor(j, 0U));
        for (i = 0U; i < 128U; i++)
        {
            OLED_CHECK(OLED_WriteData(0x00U));
        }
    }
    return HAL_OK;
}

HAL_StatusTypeDef OLED_ShowChar(uint8_t Line, uint8_t Column, char Char)
{
    uint8_t i;

    if ((Char < ' ') || (Char > '~'))
    {
        return HAL_ERROR;
    }

    OLED_CHECK(OLED_SetCursor((uint8_t)((Line - 1U) * 2U),
                              (uint8_t)((Column - 1U) * 8U)));
    for (i = 0U; i < 8U; i++)
    {
        OLED_CHECK(OLED_WriteData(OLED_F8x16[Char - ' '][i]));
    }

    OLED_CHECK(OLED_SetCursor((uint8_t)((Line - 1U) * 2U + 1U),
                              (uint8_t)((Column - 1U) * 8U)));
    for (i = 0U; i < 8U; i++)
    {
        OLED_CHECK(OLED_WriteData(OLED_F8x16[Char - ' '][i + 8U]));
    }
    return HAL_OK;
}

HAL_StatusTypeDef OLED_ShowString(uint8_t Line, uint8_t Column, const char *String)
{
    uint8_t i;

    if (String == NULL)
    {
        return HAL_ERROR;
    }

    for (i = 0U; String[i] != '\0'; i++)
    {
        OLED_CHECK(OLED_ShowChar(Line, (uint8_t)(Column + i), String[i]));
    }
    return HAL_OK;
}

/**
  * @brief  OLED次方函数
  * @retval 返回值等于X的Y次方
  */
static uint32_t OLED_Pow(uint32_t X, uint32_t Y)
{
    uint32_t Result = 1U;

    while (Y-- > 0U)
    {
        Result *= X;
    }
    return Result;
}

/**
  * @brief  OLED显示数字（十进制，正数）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：0~4294967295
  * @param  Length 要显示数字的长度，范围：1~10
  * @retval 无
  */
HAL_StatusTypeDef OLED_ShowNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
	uint8_t i;
	for (i = 0; i < Length; i++)							
	{
		OLED_CHECK(OLED_ShowChar(Line, Column + i, Number / OLED_Pow(10, Length - i - 1) % 10 + '0'));
	}
	return HAL_OK;
}

/**
  * @brief  OLED显示数字（十进制，带符号数）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：-2147483648~2147483647
  * @param  Length 要显示数字的长度，范围：1~10
  * @retval 无
  */
HAL_StatusTypeDef OLED_ShowSignedNum(uint8_t Line, uint8_t Column, int32_t Number, uint8_t Length)
{
	uint8_t i;
	uint32_t Number1;
	if (Number >= 0)
	{
		OLED_CHECK(OLED_ShowChar(Line, Column, '+'));
		Number1 = (uint32_t)Number;
	}
	else
	{
		OLED_CHECK(OLED_ShowChar(Line, Column, '-'));
		/* 无符号取负可安全处理 INT32_MIN。 */
		Number1 = 0U - (uint32_t)Number;
	}
	for (i = 0; i < Length; i++)							
	{
		OLED_CHECK(OLED_ShowChar(Line, Column + i + 1, Number1 / OLED_Pow(10, Length - i - 1) % 10 + '0'));
	}
	return HAL_OK;
}

/**
  * @brief  OLED显示数字（十六进制，正数）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：0~0xFFFFFFFF
  * @param  Length 要显示数字的长度，范围：1~8
  * @retval 无
  */
HAL_StatusTypeDef OLED_ShowHexNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
	uint8_t i, SingleNumber;
	for (i = 0; i < Length; i++)							
	{
		SingleNumber = Number / OLED_Pow(16, Length - i - 1) % 16;
		if (SingleNumber < 10)
		{
			OLED_CHECK(OLED_ShowChar(Line, Column + i, SingleNumber + '0'));
		}
		else
		{
			OLED_CHECK(OLED_ShowChar(Line, Column + i, SingleNumber - 10 + 'A'));
		}
	}
	return HAL_OK;
}

/**
  * @brief  OLED显示数字（二进制，正数）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：0~1111 1111 1111 1111
  * @param  Length 要显示数字的长度，范围：1~16
  * @retval 无
  */
HAL_StatusTypeDef OLED_ShowBinNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
	uint8_t i;
	for (i = 0; i < Length; i++)							
	{
		OLED_CHECK(OLED_ShowChar(Line, Column + i, Number / OLED_Pow(2, Length - i - 1) % 2 + '0'));
	}
	return HAL_OK;
}

/**
  * @brief  OLED初始化
  * @param  无
  * @retval 无
  */
HAL_StatusTypeDef OLED_Init(void)
{
    /* 命令及顺序与原驱动一致；上电等待由 app_OLED 非阻塞完成。 */
    static const uint8_t init_commands[] = {
        0xAEU,
        0xD5U, 0x80U,
        0xA8U, 0x3FU,
        0xD3U, 0x00U,
        0x40U,
        0xA1U,
        0xC8U,
        0xDAU, 0x12U,
        0x81U, 0xCFU,
        0xD9U, 0xF1U,
        0xDBU, 0x30U,
        0xA4U,
        0xA6U,
        0x8DU, 0x14U,
        0xAFU
    };
    uint8_t i;

    for (i = 0U; i < sizeof(init_commands); i++)
    {
        OLED_CHECK(OLED_WriteCommand(init_commands[i]));
    }

    return OLED_Clear();
}
