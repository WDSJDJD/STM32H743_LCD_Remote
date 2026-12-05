/**
 ******************************************************************************
 * @file    lcd.h
 * @brief   ST7796S 480x320 TFT LCD driver, 16-bit 8080 parallel bus
 *          driven by STM32H743 FMC in asynchronous SRAM mode.
 *
 *  总线接法：  CS -> FMC_NE1    RS/DC -> FMC_Ax    WR -> FMC_NWE
 *              RD -> FMC_NOE    D0..D15 -> FMC_D0..D15
 ******************************************************************************
 */
#ifndef __LCD_H__
#define __LCD_H__

#include "main.h"
#include <stdint.h>

/* ======================= 屏幕参数 ======================= */
#define LCD_WIDTH        480
#define LCD_HEIGHT       320

/* ======================= FMC 地址映射 =======================
 * 本工程实际接线（见 Core/Src/fmc.c 的 GPIO 注释）：
 *      PF0 ------> FMC_A0      <- 这一根就是屏的 RS / DC
 *      PC7 ------> FMC_NE1     <- 屏的 CS
 *      PD4/PD5 ---> FMC_NOE/NWE
 *      D0..D15 ---> PD/PE 上的 FMC_D0..D15
 *
 * 16 位总线下的偏移公式：  offset = 1 << (n + 1)
 *      A0  -> 0x6000_0002   <- 本工程
 *      A6  -> 0x6000_0080
 *      A16 -> 0x6002_0000
 *      A18 -> 0x6008_0000
 * ！！！这一项接错，屏幕就是全白/花屏 ！！！
 */
#define LCD_FMC_BASE        0x60000000UL      /* FMC Bank1, NE1 */
#define LCD_RS_A_INDEX      0                 /* RS 接在 FMC_A0 上 */

#define LCD_REG_ADDR        (LCD_FMC_BASE)
#define LCD_DATA_ADDR       (LCD_FMC_BASE + (1UL << (LCD_RS_A_INDEX + 1)))

#define LCD_REG   (*(__IO uint16_t *)LCD_REG_ADDR)
#define LCD_DAT   (*(__IO uint16_t *)LCD_DATA_ADDR)

/* ======================= 编译开关 ======================= */
/* 背光是否用 TIM1_CH1(PA8) 的 PWM 控制（1 = 用；0 = PA8 当普通 GPIO 开关） */
#define LCD_USE_PWM_BACKLIGHT   1
/* 是否启用 MDMA 异步刷屏（1 = 用，需要 stm32h7xx_it.c 里有 MDMA_IRQHandler） */
#define LCD_USE_MDMA            0

/* ======================= 基础读写 ======================= */
static inline void LCD_WriteCmd(uint16_t cmd)  { LCD_REG = cmd; }
static inline void LCD_WriteData(uint16_t dat) { LCD_DAT = dat; }
static inline uint16_t LCD_ReadData(void)      { return LCD_DAT; }

/* ======================= API ======================= */
void     LCD_Init(void);
void     LCD_SetWindow(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2);
void     LCD_Fill(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color);
void     LCD_DrawPixel(uint16_t x, uint16_t y, uint16_t color);
uint32_t LCD_ReadID(void);          /* ST7796S 应为 0x007796 */
void     LCD_Backlight(uint8_t percent);

/* 整块像素写入（LVGL flush 用） */
void     LCD_Blit(const uint16_t *buf, uint32_t px_count);

#if LCD_USE_MDMA
extern MDMA_HandleTypeDef hmdma_lcd;
void     LCD_MDMA_Init(void);
void     LCD_BlitAsync(const uint16_t *buf, uint32_t px_count);
void     LCD_WaitBlitDone(void);
/* 注册“搬运完成”回调，供 LVGL 调用 lv_display_flush_ready() */
void     LCD_SetFlushDoneCallback(void (*cb)(void));
#endif

#endif /* __LCD_H__ */
