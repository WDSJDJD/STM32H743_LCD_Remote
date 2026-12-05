/**
  ******************************************************************************
  * @file    app_lvgl.c
  * @brief   LVGL 集成层实现 —— 把 LCD / 触摸 / LVGL / 界面装起来
  *
  *  分层关系（依赖方向严格单向，向下）：
  *
  *      app_rtos_task.c   任务层：创建 LvglTask，跑 lv_timer_handler()
  *        |
  *      app_lvgl.c        ← 本文件：驱动层，只做初始化，**不含 RTOS**
  *        |
  *      ui.c              纯界面，PC 模拟器和板子共用同一份，零硬件依赖
  *        |
  *      lv_port_disp/indev.c   LVGL 的显示 / 输入设备注册
  *        |
  *      lcd.c / touch.c   最底层驱动
  *
  *  ★ 本文件不 include cmsis_os2.h、不创建任务、不调用 osDelay。
  *    任务的创建和循环在 app_rtos_task.c 里。
  *
  *  为什么初始化全放在调度器启动之前：
  *    LCD_Init() 里全是 HAL_Delay()（屏复位要等几百毫秒）。放在任务里也能跑，
  *    但会和任务切换、LVGL 内部状态纠缠，出问题很难查。
  *    放在 osKernelStart() 之前是单线程的，时序完全确定。
  *    此时 HAL_Delay() 走的是 TIM6 时基（不是 SysTick），是正常的。
  ******************************************************************************
  */
#include "app_lvgl.h"

#include "main.h"
#include "lcd.h"
#include "tim.h"   /* htim1: PWM backlight */
#include "touch.h"

#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "ui.h"

/* 中文字体由 tools/lvgl_font_gen.py 生成 */
LV_FONT_DECLARE(lv_font_ui_16);

/* ==========================================================================
 *  TEST_LEVEL == 2：触摸校准界面
 *
 *  摸屏幕上四个红角，读 RAW 行（GT1151 原始坐标）就能反推出
 *  USER/touch.h 里那 5 个映射参数该怎么填。详见 touch.h 的注释。
 * ========================================================================== */
#if (TEST_LEVEL == 2)

static lv_obj_t * s_cal_raw;
static lv_obj_t * s_cal_map;
static lv_obj_t * s_cal_cfg;

static void cal_timer_cb(lv_timer_t * t)
{
    uint16_t rx = 0, ry = 0, mx = 0, my = 0;

    (void)t;

    if (GT_ReadCal(&rx, &ry, &mx, &my)) {
        lv_obj_set_style_text_color(s_cal_raw, lv_color_hex(0x2FA8FF), 0);
        lv_label_set_text_fmt(s_cal_raw, "RAW  %u , %u", (unsigned)rx, (unsigned)ry);

        lv_obj_set_style_text_color(s_cal_map, lv_color_hex(0x40E060), 0);
        lv_label_set_text_fmt(s_cal_map, "MAP  %u , %u", (unsigned)mx, (unsigned)my);
    } else {
        lv_obj_set_style_text_color(s_cal_raw, lv_color_hex(0x607080), 0);
        lv_label_set_text(s_cal_raw, "RAW  ---- , ----");

        lv_obj_set_style_text_color(s_cal_map, lv_color_hex(0x406050), 0);
        lv_label_set_text(s_cal_map, "MAP  ---- , ----");
    }
}

static void cal_screen_init(void)
{
    lv_obj_t * scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);

    /* 四个角各一个红方块：手指按在方块中心，就知道那个角的坐标 */
    static const lv_align_t al[4] = {
        LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_RIGHT,
        LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_BOTTOM_RIGHT
    };
    for (int i = 0; i < 4; i++) {
        lv_obj_t * c = lv_obj_create(scr);
        lv_obj_set_size(c, 28, 28);
        lv_obj_set_style_bg_color(c, lv_color_hex(0xE03030), 0);
        lv_obj_set_style_border_width(c, 0, 0);
        lv_obj_set_style_radius(c, 0, 0);
        lv_obj_align(c, al[i], 0, 0);
    }

    lv_obj_t * title = lv_label_create(scr);
    lv_obj_set_style_text_font(title, &lv_font_ui_16, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xE8EEF5), 0);
    lv_label_set_text(title, "触摸校准：按住四个红角");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 40);

    s_cal_raw = lv_label_create(scr);
    lv_obj_set_style_text_font(s_cal_raw, &lv_font_ui_16, 0);
    lv_obj_align(s_cal_raw, LV_ALIGN_CENTER, 0, -24);
    lv_label_set_text(s_cal_raw, "RAW  ---- , ----");

    s_cal_map = lv_label_create(scr);
    lv_obj_set_style_text_font(s_cal_map, &lv_font_ui_16, 0);
    lv_obj_align(s_cal_map, LV_ALIGN_CENTER, 0, 8);
    lv_label_set_text(s_cal_map, "MAP  ---- , ----");

    s_cal_cfg = lv_label_create(scr);
    lv_obj_set_style_text_color(s_cal_cfg, lv_color_hex(0x8A9AAC), 0);
    lv_label_set_text_fmt(s_cal_cfg, "swap=%d invX=%d invY=%d raw=%d x %d",
                          TP_SWAP_XY, TP_INVERT_X, TP_INVERT_Y,
                          TP_RAW_X_MAX, TP_RAW_Y_MAX);
    lv_obj_align(s_cal_cfg, LV_ALIGN_BOTTOM_MID, 0, -16);

    lv_timer_create(cal_timer_cb, 100, NULL);
}
#endif /* TEST_LEVEL == 2 */

/* ==========================================================================
 *  调度器启动之前：硬件 + LVGL + 界面
 * ========================================================================== */

void app_lvgl_boot(void)
{

#if (TEST_LEVEL == 5)
    /* ======================================================================
     * 纯背光测试（TEST_LEVEL = 5）
     *
     * 完全不碰 FMC / LCD / 触摸 / LVGL，只把 PA8(TIM1_CH1) 开到 100%，
     * 然后死循环停在这里。
     *
     * 区分两种故障：
     *   A. 背光亮了 -> 屏和背光驱动都正常，问题在 LCD_Init()(FMC) 卡死
     *   B. 背光不亮 -> 硬件问题：背光供电 / 升压 / PA8 / 屏供电
     * ====================================================================== */
    {
        GPIO_InitTypeDef gp;

        __HAL_RCC_GPIOA_CLK_ENABLE();

        gp.Pin   = GPIO_PIN_8;
        gp.Mode  = GPIO_MODE_OUTPUT_PP;
        gp.Pull  = GPIO_NOPULL;
        gp.Speed = GPIO_SPEED_FREQ_LOW;
        HAL_GPIO_Init(GPIOA, &gp);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);

        __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, htim1.Init.Period);
        HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
    }

    for (;;)
    {
        __NOP();
    }
#endif

    /* ---- 1. 屏幕：ST7796S over FMC(8080) ---- */
    LCD_Init();
    LCD_Backlight(80);

#if (TEST_LEVEL == 1)
    /* 底层自检：红 | 绿 | 蓝 三个色块。
       不需要触摸/LVGL/RTOS，画完就停在这儿，调度器不会启动。 */
    LCD_Fill(  0, 0, 159, LCD_HEIGHT - 1, 0xF800);
    LCD_Fill(160, 0, 319, LCD_HEIGHT - 1, 0x07E0);
    LCD_Fill(320, 0, 479, LCD_HEIGHT - 1, 0x001F);
    for (;;) { }
#endif

    LCD_Fill(0, 0, LCD_WIDTH - 1, LCD_HEIGHT - 1, 0x0000);

    /* ---- 2. 触摸：GT1151 over I2C1 ---- */
    GT_Init();

    /* ---- 3. LVGL 内核与显示/输入设备 ----
       lv_init() 在 LV_USE_OS = LV_OS_CMSIS_RTOS2 下会创建递归互斥量。
       FreeRTOS 允许在 osKernelStart() 之前创建内核对象，所以这里是安全的。 */
    lv_init();
    lv_port_disp_init();
    lv_port_indev_init();

    /* ---- 4. 界面（和 PC 模拟器共用 ui.c）---- */
#if (TEST_LEVEL == 2)                                                                                                                                                                         
    cal_screen_init();
#else
    /* ui.c 不能直接碰硬件，所以"亮度"滑条要通过回调钩子接过来。
       LCD_Backlight 的签名 void(uint8_t) 正好匹配。 */
    ui_set_backlight_cb(LCD_Backlight);
    ui_init();
#endif
}
