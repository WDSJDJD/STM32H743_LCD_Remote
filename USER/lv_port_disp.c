/**
 ******************************************************************************
 * @file    lv_port_disp.c
 * @brief   LVGL v9 display port for ST7796S (480x320) on STM32H743 FMC.
 *
 *  依赖： lvgl v9.x (release/v9.3 或更高)
 *        编译时需定义宏 LV_CONF_INCLUDE_SIMPLE
 ******************************************************************************
 */
#include "lvgl.h"
#include "lcd.h"

/* ======================= 配置 ======================= */

#define MY_DISP_HOR_RES     LCD_WIDTH       /* 480 */
#define MY_DISP_VER_RES     LCD_HEIGHT      /* 320 */

/* 每个绘制缓冲区的高度（行数）。
 *   RAM 占用 = 480 * BUF_LINES * 2 字节
 *   40 行 -> 38400 字节/块，双缓冲共 76800 字节
 *   想省 RAM 就减到 20~30，想更流畅就加到 60（需要更多 RAM）。 */
#define BUF_LINES           40

/* 绘制缓冲区是否放到 AXI SRAM (RAM_D1, 0x24000000)。
 *   0 = 放在默认 RAM 段（DTCM 0x20000000），开箱即用
 *   1 = 放在 AXI SRAM，需要先按 README 在 .ld 里加 .lvgl_buf 段
 *       （推荐：DTCM 只有 128KB，双缓冲 + 其它变量容易撑爆） */
#define LVGL_USE_RAM_D1     0

#if LVGL_USE_RAM_D1
  #define LVGL_BUF_ATTR     __attribute__((section(".lvgl_buf"), aligned(32)))
#else
  #define LVGL_BUF_ATTR     __attribute__((aligned(32)))
#endif

/* ======================= 缓冲区 ======================= */

static uint8_t draw_buf1[MY_DISP_HOR_RES * BUF_LINES * 2] LVGL_BUF_ATTR;
static uint8_t draw_buf2[MY_DISP_HOR_RES * BUF_LINES * 2] LVGL_BUF_ATTR;

static lv_display_t *s_disp = NULL;

#if LCD_USE_MDMA
static void lcd_flush_done(void)
{
    lv_display_flush_ready(s_disp);
}
#endif

/* ======================= flush 回调 ======================= */

static void disp_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    uint32_t px = (uint32_t)(area->x2 - area->x1 + 1)
                * (uint32_t)(area->y2 - area->y1 + 1);

    LCD_SetWindow(area->x1, area->y1, area->x2, area->y2);

    /* 若颜色红蓝颠倒（且不想改 MADCTL 的 BGR 位），打开下面这两行，
     * 并把 #include "src/draw/sw/lv_draw_sw.h" 加到文件顶部。 */
    /* lv_draw_sw_rgb565_swap(px_map, px); */

#if LCD_USE_MDMA
    LCD_BlitAsync((const uint16_t *)px_map, px);
    /* 传输完成后由 lcd_flush_done() 调 lv_display_flush_ready() */
#else
    LCD_Blit((const uint16_t *)px_map, px);
    lv_display_flush_ready(disp);           /* 千万不要漏！漏了只刷一次 */
#endif
}

#if LCD_USE_MDMA
static void disp_flush_wait_cb(lv_display_t *disp)
{
    (void)disp;
    LCD_WaitBlitDone();
}
#endif

/* ======================= tick ======================= */

static uint32_t tick_get_cb(void)
{
    /* LVGL 需要 1ms 单调递增的时基。
       注意：SysTick 已经被 FreeRTOS 独占做任务调度，
       HAL_GetTick() 现在由 TIM6 中断驱动 —— 见
       Core/Src/stm32h7xx_hal_timebase_tim.c。
       只读 uwTick，任何任务/中断里调用都安全。 */
    return HAL_GetTick();
}

/* ======================= 初始化 ======================= */

void lv_port_disp_init(void)
{
    lv_tick_set_cb(tick_get_cb);            /* v9 API；v8 用的是 LV_TICK_CUSTOM */

    s_disp = lv_display_create(MY_DISP_HOR_RES, MY_DISP_VER_RES);
    lv_display_set_flush_cb(s_disp, disp_flush_cb);

    /* 双缓冲 + PARTIAL 模式：LVGL 渲染一块，同时另一块被刷出去 */
    lv_display_set_buffers(s_disp, draw_buf1, draw_buf2, sizeof(draw_buf1),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);

    /* 单缓冲就把上面那行换成：
     * lv_display_set_buffers(s_disp, draw_buf1, NULL, sizeof(draw_buf1),
     *                        LV_DISPLAY_RENDER_MODE_PARTIAL);
     */

#if LCD_USE_MDMA
    LCD_SetFlushDoneCallback(lcd_flush_done);
    lv_display_set_flush_wait_cb(s_disp, disp_flush_wait_cb);
#endif
}
