/**
  ******************************************************************************
  * @file    ui.h
  * @brief   界面层总入口（手机式的桌面 + app 导航）
  *
  *  ── 界面层结构 ──
  *
  *      ui.c            导航框架：状态栏、页面切换、顶部下拉手势
  *      ui_home.c       桌面（3x2 图标网格）
  *      ui_apps.c       六个 app 页面
  *      ui_ctrlcenter.c 下拉控制中心（亮度调节等）
  *      ui_widgets.c    可复用零件（标签/卡片/电池图标）
  *      ui_theme.h      配色与尺寸
  *
  *  ── 铁律 ──
  *      界面层**零硬件依赖**：只允许 include lvgl.h 和各种 ui_*.h，
  *      以及契约层 app_data.h。
  *      不允许出现 HAL / lcd.h / touch.h / cmsis_os2.h / FreeRTOS.h。
  *      这是 PC 模拟器能跑同一份代码的唯一原因。
  ******************************************************************************
  */
#ifndef __UI_H__
#define __UI_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================ app 清单 ============================
 * 顺序要和桌面图标、ui_apps.c 里的页面一一对应。
 * UI_APP_COUNT 除了当"数量"，还兼作"一个都不显示"的哨兵值。 */
typedef enum {
    UI_APP_JOY = 0,         /**< 摇杆 */
    UI_APP_LORA,            /**< 无线 */
    UI_APP_BATT,            /**< 电池 */
    UI_APP_SETTINGS,        /**< 设置 */
    UI_APP_WIDGETS,         /**< 控件演示 */
    UI_APP_ABOUT,           /**< 关于 */
    UI_APP_COUNT            /**< 数量；传给 ui_apps_show() 表示全部隐藏 */
} ui_app_id_t;

/* ============================ 生命周期 ============================ */

/** 建立整个界面。调用前请先完成 lv_init() 和显示/输入设备的注册，
 *  并且要在 osKernelStart() 之前（界面对象都在调度器开始前建好）。 */
void ui_init(void);

/**
  * @brief  调试用：启动时直接停在第 idx 个界面。
  *      0 = 桌面（默认）
  *      1 = 摇杆   2 = 无线   3 = 电池
  *      4 = 设置   5 = 控件   6 = 关于
  *  必须在 ui_init() 之前调用。PC 模拟器从命令行参数传进来。
  */
void ui_set_start_tab(uint32_t idx);

/* ============================ 导航 ============================ */

/** 打开某个 app（桌面点图标时由 ui_home.c 调用） */
void ui_open_app(ui_app_id_t id);

/** 回到桌面 */
void ui_go_home(void);

/** 当前是否在桌面（非 0 表示是） */
int  ui_is_home(void);

/* ============================ 背光 ============================ */

typedef void (*ui_backlight_cb_t)(uint8_t percent);

/**
  * @brief  注册背光回调。
  *         界面层不能直接碰硬件，所以亮度只能通过这个回调甩给平台层。
  *         STM32 侧注册成 LCD_Backlight()；PC 模拟器不注册（没有背光）。
  *         必须在 ui_init() 之前调用。
  */
void ui_set_backlight_cb(ui_backlight_cb_t cb);

/** 当前亮度百分比（界面自己维护的唯一真相） */
uint8_t ui_get_backlight(void);

/**
  * @brief  设置亮度：更新内部状态 + 调硬件回调 + 同步所有滑条。
  *         控制中心和设置页的滑条都调它，所以两边永远一致。
  */
void ui_set_backlight(uint8_t pct);

#ifdef __cplusplus
}
#endif

#endif /* __UI_H__ */
