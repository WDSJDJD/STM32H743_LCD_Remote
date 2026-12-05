/**
 ******************************************************************************
 * @file    touch.c
 * @brief   Goodix GT1151 driver for STM32H743 (I2C @400kHz)
 ******************************************************************************
 */
#include "touch.h"
#include "i2c.h"        /* hi2c1 —— 按你自己用的 I2C 实例修改 */
#include "lcd.h"        /* LCD_WIDTH / LCD_HEIGHT */

/* ======================= 寄存器 ======================= */
#define GT_REG_PID          0x8140
#define GT_REG_STATUS       0x814E
#define GT_REG_POINT1       0x8150

#define GT_I2C_TIMEOUT      50U

/* ======================= 坐标映射参数 =======================
 * TP_SWAP_XY / TP_INVERT_X / TP_INVERT_Y / TP_RAW_X_MAX / TP_RAW_Y_MAX
 * 这几个宏定义在 touch.h 里（校准界面 main.c 也要用），带完整推导说明。 */

/* ======================= 内部状态 ======================= */
static uint16_t gt_dev_addr = 0;        /* HAL 用的 8 位地址 */
static uint8_t  gt_addr7    = 0;        /* 7 位地址，调试用 */

/* ======================= I2C 读写封装 ======================= */
static HAL_StatusTypeDef gt_read(uint16_t reg, uint8_t *buf, uint16_t len)
{
    return HAL_I2C_Mem_Read(&hi2c1, gt_dev_addr, reg,
                            I2C_MEMADD_SIZE_16BIT, buf, len, GT_I2C_TIMEOUT);
}

static HAL_StatusTypeDef gt_write(uint16_t reg, const uint8_t *buf, uint16_t len)
{
    return HAL_I2C_Mem_Write(&hi2c1, gt_dev_addr, reg,
                             I2C_MEMADD_SIZE_16BIT, (uint8_t *)buf, len,
                             GT_I2C_TIMEOUT);
}

/* ======================= 坐标映射 =======================
 * 把 GT1151 的原始读数 (rx, ry) 换算成屏幕坐标 (sx, sy) */
static void tp_map(uint16_t *x, uint16_t *y)
{
    uint16_t rx = *x, ry = *y;      /* GT1151 原始读数 */
    uint32_t sx, sy;

#if TP_SWAP_XY
    /* 屏幕横向 <- 原始 Y ；屏幕纵向 <- 原始 X */
    sx = (uint32_t)ry * LCD_WIDTH  / TP_RAW_Y_MAX;
    sy = (uint32_t)rx * LCD_HEIGHT / TP_RAW_X_MAX;
#else
    /* 屏幕横向 <- 原始 X ；屏幕纵向 <- 原始 Y */
    sx = (uint32_t)rx * LCD_WIDTH  / TP_RAW_X_MAX;
    sy = (uint32_t)ry * LCD_HEIGHT / TP_RAW_Y_MAX;
#endif

    if (sx >= LCD_WIDTH)  sx = LCD_WIDTH  - 1;
    if (sy >= LCD_HEIGHT) sy = LCD_HEIGHT - 1;

#if TP_INVERT_X
    sx = LCD_WIDTH  - 1 - sx;
#endif
#if TP_INVERT_Y
    sy = LCD_HEIGHT - 1 - sy;
#endif

    *x = (uint16_t)sx;
    *y = (uint16_t)sy;
}

/* ======================= 对外接口 ======================= */

uint8_t GT_Init(void)
{
    static const uint8_t candidates[2] = { 0x14, 0x5D };  /* 7 位地址 */
    uint8_t pid[4];

    /* --- 硬复位（CTP_RST = PB1） --- */
    HAL_GPIO_WritePin(CTP_RST_GPIO_Port, CTP_RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(20);
    HAL_GPIO_WritePin(CTP_RST_GPIO_Port, CTP_RST_Pin, GPIO_PIN_SET);
    HAL_Delay(120);

    /* --- 探测 I2C 地址并读产品 ID 二次确认 --- */
    for (uint8_t i = 0; i < 2; i++) {
        gt_dev_addr = (uint16_t)candidates[i] << 1;

        if (HAL_I2C_IsDeviceReady(&hi2c1, gt_dev_addr, 3, GT_I2C_TIMEOUT) != HAL_OK) {
            continue;
        }

        pid[0] = pid[1] = pid[2] = pid[3] = 0;
        if (gt_read(GT_REG_PID, pid, 4) == HAL_OK) {
            gt_addr7 = candidates[i];
            return 0;                       /* 找到 */
        }
    }

    gt_dev_addr = 0;
    return 1;                               /* 没找到 */
}

uint8_t GT_GetAddress(void)
{
    return gt_addr7;
}

uint8_t GT_ReadProductID(char id[5])
{
    uint8_t pid[4];

    if (gt_dev_addr == 0) return 1;
    if (gt_read(GT_REG_PID, pid, 4) != HAL_OK) return 1;

    id[0] = (char)pid[0];
    id[1] = (char)pid[1];
    id[2] = (char)pid[2];
    id[3] = (char)pid[3];
    id[4] = '\0';
    return 0;
}

/* 只读原始坐标，不做任何映射。触摸校准用。 */
uint8_t GT_ReadRaw(uint16_t *raw_x, uint16_t *raw_y)
{
    uint8_t status = 0;
    uint8_t point[4];
    uint8_t zero = 0;
    uint8_t n;
    uint8_t pressed = 0;

    if (gt_dev_addr == 0) return 0;

    if (gt_read(GT_REG_STATUS, &status, 1) != HAL_OK) {
        return 0;
    }

    /* bit7 = 0 表示坐标尚未更新，直接返回，省一次 I2C 事务 */
    if ((status & 0x80) == 0) {
        return 0;
    }

    n = status & 0x0F;

    if (n > 0 && n <= 5) {
        /* 0x8150: X低, X高, Y低, Y高 */
        if (gt_read(GT_REG_POINT1, point, 4) == HAL_OK) {
            *raw_x = (uint16_t)point[0] | ((uint16_t)point[1] << 8);
            *raw_y = (uint16_t)point[2] | ((uint16_t)point[3] << 8);
            pressed = 1;
        }
    }

    /* 必须清状态寄存器，否则 GT 不会更新下一帧坐标 */
    (void)gt_write(GT_REG_STATUS, &zero, 1);

    return pressed;
}

uint8_t GT_Read(TouchState *ts)
{
    uint16_t rx = 0, ry = 0;

    ts->pressed = 0;

    if (!GT_ReadRaw(&rx, &ry)) {
        return 0;
    }

    tp_map(&rx, &ry);

    ts->x = rx;
    ts->y = ry;
    ts->pressed = 1;

    return 1;
}

/* 一次读取，同时给出原始值和映射后的屏幕坐标。触摸校准界面用。 */
uint8_t GT_ReadCal(uint16_t *raw_x, uint16_t *raw_y, uint16_t *map_x, uint16_t *map_y)
{
    uint16_t rx = 0, ry = 0;

    if (!GT_ReadRaw(&rx, &ry)) {
        return 0;
    }

    *raw_x = rx;
    *raw_y = ry;

    *map_x = rx;
    *map_y = ry;
    tp_map(map_x, map_y);

    return 1;
}
