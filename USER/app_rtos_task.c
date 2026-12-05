/**
  ******************************************************************************
  * @file    app_rtos_task.c
  * @brief   **任务层**实现 —— 全工程所有 FreeRTOS 任务都在这里
  *
  *  ── 本文件做什么 / 不做什么 ──
  *      做：  创建任务、决定任务优先级和栈、在循环里搬运数据
  *      不做：碰寄存器、配外设、建 LVGL 控件
  *            那些都是驱动层（app_lvgl.c / app_input.c / ui.c）的事
  *
  *  ── 数据流 ──
  *
  *      InputTask                              LvglTask
  *      ─────────                              ────────
  *      app_input_read_raw()  ADC 五通道
  *              │
  *          一阶低通
  *              │
  *      ┌───────┴────────┐
  *      ▼                ▼
  *  app_input_normalize  app_batt_set()     ┌──────────────────┐
  *      │                │                   │  lv_timer_handler │
  *      ▼                ▼                   │  处理 LVGL 定时器  │
  *  app_joy_set()   g_app.batt_mv/pct        │  其中包括 ui.c 里  │
  *      │                │                   │  那个 100ms 的    │
  *      └───────┬────────┘                   │  tick_cb          │
  *              ▼                            └────────┬─────────┘
  *           g_app  ──────────────────────────────────┘
  *       （契约层，标量无锁 / 字符串 seqlock）   读出来更新控件
  *
  *  ★ 编码：本文件是 UTF-8。用记事本/Keil 另存时务必选 UTF-8，别存成 ANSI，
  *    否则 armclang 会报 "source file is not valid UTF-8"。
  ******************************************************************************
  */
#include "app_rtos_task.h"

#include "app_input.h"      /* 驱动层接口 + 标定宏 */
#include "app_data.h"       /* g_app 的 setter */
#include "app_lvgl.h"       /* APP_LVGL_MAX_SLEEP_MS 等 */
#include "main.h"           /* Error_Handler() */
#include "cmsis_os2.h"
#include "lvgl.h"           /* lv_timer_handler / LV_NO_TIMER_READY */

/* ==========================================================================
 *  LvglTask
 * ========================================================================== */

static osThreadId_t s_lvgl_thread = NULL;

void app_lvgl_start(void)
{
    const osThreadAttr_t attr = {
        .name       = APP_LVGL_TASK_NAME,
        .stack_size = APP_LVGL_TASK_STACK,      /* 字节 */
        .priority   = osPriorityAboveNormal,    /* 比 InputTask 高，界面优先 */
    };

    s_lvgl_thread = osThreadNew(app_lvgl_task, NULL, &attr);

    if (s_lvgl_thread == NULL) {
        /* 任务建不起来基本都是 FreeRTOS 堆不够，
           把 FreeRTOSConfig.h 里的 configTOTAL_HEAP_SIZE 调大。 */
        Error_Handler();
    }
}

void app_lvgl_task(void *argument)
{
    (void)argument;

    for (;;) {
        /* lv_timer_handler() 处理所有 LVGL 定时器（刷新、动画、
           以及 ui.c 里那个 100ms 的 tick_cb），
           返回"距离下一个定时器到期还有多少毫秒"。

           ★ LVGL 内部会动控件树，必须只在**这一个任务**里串行执行。
             以后别的任务（CommsTask / AppTask）想直接改界面，
             必须用 lv_lock() / lv_unlock() 包起来。
             更好的做法是：别的任务只写 g_app，让 ui.c 自己来读 ——
             现在的架构就是这样，所以根本没有加锁的需要。 */
        uint32_t ms = lv_timer_handler();

        /* 没有定时器时返回 LV_NO_TIMER_READY(0xFFFFFFFF)，
           不夹住的话 osDelay 会睡 49 天（真的）。 */
        if (ms == LV_NO_TIMER_READY || ms > APP_LVGL_MAX_SLEEP_MS) {
            ms = APP_LVGL_MAX_SLEEP_MS;
        }

        osDelay(ms ? ms : 1U);      /* 传 0 会让出 CPU 但立刻回来，等于白转 */
    }
}

/* ==========================================================================
 *  InputTask
 * ========================================================================== */

static osThreadId_t s_input_thread = NULL;

void app_input_start(void)
{
    const osThreadAttr_t attr = {
        .name       = APP_INPUT_TASK_NAME,
        .stack_size = APP_INPUT_TASK_STACK,     /* 字节 */
        .priority   = osPriorityNormal,         /* 低于 LvglTask，界面优先 */
    };

    s_input_thread = osThreadNew(app_input_task, NULL, &attr);

    if (s_input_thread == NULL) {
        Error_Handler();
    }
}

/**
  * @brief  把驱动层给的原始归一化值，按安装方向变成界面坐标。
  *
  *  ROT90 是坐标旋转（X' = Y, Y' = -X），SIGN 是单轴取反。
  *  两者效果会叠加，所以调方向时一次只动一个，否则会互相抵消、
  *  看半天不知道为什么没变化。见 app_input.h 的说明。
  *
  *  @param  idx  0 = 摇杆1，1 = 摇杆2
  */
static void joy_apply_orientation(int idx, int16_t *x, int16_t *y)
{
    int16_t tx = *x;
    int16_t ty = *y;
    int16_t rx;
    int16_t ry;
    int8_t  sx;
    int8_t  sy;

    if (idx == 0) {
#if APP_JOY1_ROT90
        rx = ty;
        ry = (int16_t)(-tx);
#else
        rx = tx;
        ry = ty;
#endif
        sx = APP_JOY1_SIGN_X;
        sy = APP_JOY1_SIGN_Y;
    } else {
#if APP_JOY2_ROT90
        rx = ty;
        ry = (int16_t)(-tx);
#else
        rx = tx;
        ry = ty;
#endif
        sx = APP_JOY2_SIGN_X;
        sy = APP_JOY2_SIGN_Y;
    }

    *x = (int16_t)(rx * sx);
    *y = (int16_t)(ry * sy);
}

void app_input_task(void *argument)
{
    /* filt[] 保存五路的低通滤波状态：0..3 是摇杆，4 是电池分压 */
    uint32_t filt[APP_INPUT_ADC_N] = { 0, 0, 0, 0, 0 };
    uint16_t raw[APP_INPUT_ADC_N];
    uint8_t  first = 1;
    uint32_t i;

    (void)argument;

    for (;;) {
        /* ---------- 采一轮原始值 ---------- */
        if (app_input_read_raw(raw)) {
            int16_t x1;
            int16_t y1;
            int16_t x2;
            int16_t y2;

            /* 五路一起做一阶低通。
               新值权重 1/N：中位附近的抖动被抹平，推到极限时又不迟钝。 */
            for (i = 0; i < APP_INPUT_ADC_N; i++) {
                if (first) {
                    filt[i] = raw[i];
                } else {
                    filt[i] = ((filt[i] * (APP_INPUT_FILTER_N - 1U)) + raw[i])
                              / APP_INPUT_FILTER_N;
                }
            }
            first = 0;

            /* 前 4 路是摇杆原始值，只给界面调试显示用 */
            for (i = 0; i < 4U; i++) {
                app_joy_set_raw((int)i, (uint16_t)filt[i]);
            }

            /* 第 5 路是电池分压。
               分压换算 + 电量曲线 + 迟滞全在 app_data.c 里，
               PC 模拟器上生成的假数据走的是同一套换算，不会两边不一致。 */
            app_batt_set((uint16_t)filt[4]);

            /* ---------- 摇杆：归一化 -> 方向 -> 发布 ---------- */
            x1 = app_input_normalize((uint16_t)filt[0]);
            y1 = app_input_normalize((uint16_t)filt[1]);
            x2 = app_input_normalize((uint16_t)filt[2]);
            y2 = app_input_normalize((uint16_t)filt[3]);

            joy_apply_orientation(0, &x1, &y1);
            joy_apply_orientation(1, &x2, &y2);

            app_joy_set(0, x1, y1);
            app_joy_set(1, x2, y2);
        }

        /* ---------- 按键 ----------
           放在 if 外面：即使 ADC 这一轮读失败，按键也要照常刷新。
           消抖状态在驱动层内部，所以这句必须按固定周期执行才有意义。 */
        app_btn_set(app_input_buttons_read());

        osDelay(APP_INPUT_PERIOD_MS);
    }
}
