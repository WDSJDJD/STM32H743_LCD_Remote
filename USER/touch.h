/**
 ******************************************************************************
 * @file    touch.h
 * @brief   Goodix GT1151 capacitive touch controller over I2C.
 *
 *  GT1151 与 GT911 共用同一套触摸数据寄存器（16 位寄存器地址）：
 *      0x8140  产品 ID (4 字节)，GT1151 通常读出 "1151"
 *      0x814E  状态寄存器  bit7 = 坐标就绪，bit3:0 = 触摸点数
 *      0x814F  第 1 点 Track ID
 *      0x8150  第 1 点 X 低 / X 高 / Y 低 / Y 高 / Size 低 / Size 高
 *      （GT1151 与 GT911 **只有配置表**的起始地址和长度不同：
 *        GT911 配置在 0x8047，GT1151 在 0x8050，长度也不同。
 *        本驱动不碰配置表，模组出厂已烧好，只读坐标，所以两者通用。）
 *
 *  从机地址：GT1151 常见 7 位地址 0x14（部分批次为 0x5D），
 *            GT_Init() 会自动探测。
 ******************************************************************************
 */
#ifndef __TOUCH_H__
#define __TOUCH_H__

#include "main.h"
#include <stdint.h>

/* ======================= 坐标映射参数 =======================
 *
 *  ★ 本工程的实测结果（480x320 横屏 + GT1151，触摸板原生 320x480 竖屏）
 *
 *  校准方法：把 main.c 的 TEST_LEVEL 改成 2，烧录后按住屏幕四个红角，
 *            记下 GT1151 的原始 X / Y（RAW 行），然后：
 *
 *    1. 沿屏幕**横向**移动时哪根原始轴变化大，那根轴就是屏幕的 X
 *         横向用 rawX -> TP_SWAP_XY = 0
 *         横向用 rawY -> TP_SWAP_XY = 1      ← 本工程
 *
 *    2. 屏幕 X 用的那根原始轴，左边读数比右边大 -> TP_INVERT_X = 1
 *       本工程 rawY：左 ≈ 0，右 ≈ 476，递增 -> INV_X = 0
 *
 *    3. 屏幕 Y 用的那根原始轴，上边读数比下边大 -> TP_INVERT_Y = 1
 *       本工程 rawX：上 ≈ 316，下 ≈ 0，递减 -> INV_Y = 1
 *
 *    4. TP_RAW_*_MAX 填两根原始轴各自的最大值 + 1
 *
 *  实测四角 RAW：TL(300,15)  TR(316,476)  BL(0,0)  BR(1,469)
 *  用下面这组参数还原，四角误差最大约 19px —— 其中约 14px 是手指按在
 *  28x28 红方块中心本身带来的，属正常范围。
 *
 *  改完参数后重新烧 TEST_LEVEL=2，看 MAP 行：按左上角应接近 (0,0)，
 *  按右下角应接近 (479,319)。
 */
#define TP_SWAP_XY      1       /* 屏幕横向 <- 触摸原始 Y */
#define TP_INVERT_X     0
#define TP_INVERT_Y     1       /* 屏幕纵向 <- 触摸原始 X，反向 */
#define TP_RAW_X_MAX    320     /* 触摸原始 X 的上限（本模组 320） */
#define TP_RAW_Y_MAX    480     /* 触摸原始 Y 的上限（本模组 480） */

typedef struct {
    uint16_t x;
    uint16_t y;
    uint8_t  pressed;
} TouchState;

/* 返回 0 = 成功找到触摸芯片 */
uint8_t  GT_Init(void);

/* 返回 1 = 当前有触摸，坐标已写入 ts（已做屏幕方向映射） */
uint8_t  GT_Read(TouchState *ts);

/* 只读原始坐标，不做任何方向/缩放映射。返回 1 = 有触摸。
   触摸校准用：摸四个角，把原始值记下来就能反推出 TP_SWAP_XY / TP_INVERT_X/Y
   和 TP_RAW_X_MAX / TP_RAW_Y_MAX 该怎么填。 */
uint8_t  GT_ReadRaw(uint16_t *raw_x, uint16_t *raw_y);

/* 一次读取，同时给出原始值和映射后的屏幕坐标（触摸校准界面用）。
   返回 1 = 有触摸，四个输出参数才有效。 */
uint8_t  GT_ReadCal(uint16_t *raw_x, uint16_t *raw_y, uint16_t *map_x, uint16_t *map_y);

/* 探测到的 7 位 I2C 地址，调试用 */
uint8_t  GT_GetAddress(void);

/* 读 4 字节产品 ID，调试用，成功返回 0 */
uint8_t  GT_ReadProductID(char id[5]);

#endif /* __TOUCH_H__ */
