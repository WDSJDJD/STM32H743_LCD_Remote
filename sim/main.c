/**
 ******************************************************************************
 * @file    main.c
 * @brief   LVGL PC 模拟器入口 —— Windows 原生后端，不需要 SDL2 / CMake
 *
 *  编译：双击 build.bat  或  .\build.ps1 [-Clean] [-Run]
 *
 *  ── 两个必须知道的坑（LVGL 9.3 Windows 后端） ──
 *
 *  坑 1：必须手动获取输入设备
 *      lv_windows_create_display() 不会自动创建鼠标/键盘的 indev。
 *      lv_windows_context.c 的消息分发是这样的：
 *          default:
 *              if(context->pointer.indev &&  lv_windows_pointer_device_...()) ...
 *      也就是说 pointer.indev 为 NULL 时，鼠标消息会被直接丢掉。
 *      而它只能由 lv_windows_acquire_pointer_indev() 创建 —— 必须自己调。
 *      官方示例（docs/.../windows.rst）就是在 lv_lock()/lv_unlock() 里
 *      依次 acquire pointer / keypad / encoder 三个设备。
 *
 *  坑 2：帧缓冲是异步建立的
 *      lv_windows_create_display() 返回时 display->buf_act 还是 NULL，
 *      真正的 lv_display_set_buffers() 发生在之后的 lv_timer_handler() 里。
 *      而刷新定时器 lv_display_refr_timer 的代码顺序是
 *          lv_timer_pause(tmr);            // 先把自己暂停
 *          if(!disp->buf_act) return;      // 再检查缓冲区，此时还没建好
 *      于是它退出后永远处于暂停状态 —— 窗口开着但什么都不画。
 ******************************************************************************
 */
#include <stdio.h>
#include <stdlib.h>
#include "lvgl.h"
#include "ui.h"
#include "app_data_sim.h"
#include "src/drivers/windows/lv_windows_display.h"
#include "src/drivers/windows/lv_windows_input.h"

#define SIM_HOR_RES   480
#define SIM_VER_RES   320

#define STEP(...)   do { printf("[sim] " __VA_ARGS__); printf("\n"); fflush(stdout); } while (0)

int main(int argc, char **argv)
{
    STEP("LVGL v%d.%d.%d  color_depth=%d",
         lv_version_major(), lv_version_minor(), lv_version_patch(), LV_COLOR_DEPTH);

    /* 可选命令行参数：启动时停在第几页 Tab
           lvgl_sim.exe 0   摇杆（默认）
           lvgl_sim.exe 1   无线
           lvgl_sim.exe 2   控件                                              */
    if (argc > 1) {
        ui_set_start_tab((uint32_t)atoi(argv[1]));
    }

    lv_init();

    lv_display_t * disp = lv_windows_create_display(
                              L"LVGL Simulator  480x320  -  STM32H743 + ST7796S",
                              SIM_HOR_RES, SIM_VER_RES, 100, true, true);
    if (disp == NULL) {
        STEP("FATAL: 创建窗口失败");
        return 1;
    }
    STEP("window created");

    /* ---- 坑 1：手动注册输入设备，否则鼠标点不动界面 ---- */
    lv_lock();
    if (lv_windows_acquire_pointer_indev(disp) == NULL) {
        STEP("FATAL: 鼠标 indev 创建失败");
        return 1;
    }
    (void)lv_windows_acquire_keypad_indev(disp);    /* 键盘（文本框输入用） */
    (void)lv_windows_acquire_encoder_indev(disp);   /* 滚轮 */
    lv_unlock();
    STEP("pointer / keypad / encoder indev acquired");

    /* ---- 坑 2：等 Windows 后端把帧缓冲建好 ---- */
    for (int i = 0; i < 200 && lv_display_get_buf_active(disp) == NULL; i++) {
        lv_timer_handler();
        lv_delay_ms(5);
    }
    if (lv_display_get_buf_active(disp) == NULL) {
        STEP("FATAL: 帧缓冲一直没建起来");
        return 1;
    }

    lv_timer_t * refr = lv_display_get_refr_timer(disp);
    if (refr) {
        lv_timer_resume(refr);          /* 唤醒被自己暂停掉的刷新定时器 */
    }
    STEP("framebuffer ready, refresh timer resumed");

    /* ---- 现在才是干净的起点：和 STM32 上做的事情一样 ---- */
    ui_init();

    /* ---- 假数据源：往 g_app 里写摇杆/按钮/LoRa 状态 ----
       必须在 ui_init() 之后：ui_init() 里会 app_data_init() 清零。
       板子上这一步换成 InputTask / CommsTask 往同一个结构里写。 */
    app_data_sim_start();

    STEP("ui_init() ok  ->  进入主循环");

    while (1) {
        uint32_t time_till_next = lv_timer_handler();

        /* 防御：没有定时器时返回 LV_NO_TIMER_READY(0xFFFFFFFF)，
           直接丢给 lv_delay_ms 等于睡 49 天 */
        if (time_till_next > 20U) {
            time_till_next = 20U;
        }
        lv_delay_ms(time_till_next);
    }

    return 0;
}
