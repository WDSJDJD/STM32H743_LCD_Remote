/**
  ******************************************************************************
  * @file    ui_theme.h
  * @brief   界面配色与尺寸常量（纯宏，不产生任何代码）
  *
  *  480x320 的屏很小，所以整体走"深色 + 高对比"，避免浅色背景吃掉可视面积。
  *
  *  ★ 这个文件属于**界面层**，只允许 include lvgl.h，
  *    不允许出现 HAL / FreeRTOS / lcd.h 之类的东西（PC 模拟器也要编它）。
  ******************************************************************************
  */
#ifndef __UI_THEME_H__
#define __UI_THEME_H__

#include "lvgl.h"

/* ============================ 配色 ============================ */

#define COL_BG        lv_color_hex(0x0A0F16)   /**< 桌面底色（最深） */
#define COL_BG2       lv_color_hex(0x111A24)   /**< 普通页面底色 */
#define COL_PANEL     lv_color_hex(0x1B2735)   /**< 卡片 */
#define COL_PANEL2    lv_color_hex(0x24323F)   /**< 卡片上的次级块 */
#define COL_SUNKEN    lv_color_hex(0x0D151D)   /**< 凹陷区（输入框/未填充滑轨） */

#define COL_ACCENT    lv_color_hex(0x2FA8FF)   /**< 主题蓝 */
#define COL_GREEN     lv_color_hex(0x3DDC84)
#define COL_AMBER     lv_color_hex(0xFFC030)
#define COL_RED       lv_color_hex(0xE03030)

#define COL_TEXT      lv_color_hex(0xE8EEF5)   /**< 主文字 */
#define COL_DIM       lv_color_hex(0x8A9AAC)   /**< 次要文字 */
#define COL_DIM2      lv_color_hex(0x53657A)   /**< 更暗（分割线/禁用） */

/* 状态栏用半透明黑，压在页面内容上 */
#define COL_STATUS    lv_color_hex(0x0A0F16)

/* ============================ 图标底色 ============================
 * 每个 app 一个颜色，纯靠颜色区分，比堆图形更好认。
 *
 * ★ 这里存的是**裸的 0xRRGGBB**，不是 lv_color_t ——
 *   因为 LVGL v9 里 lv_color_hex() 是个**函数**而不是宏，
 *   不能用在静态数组的初始化里（会报 C2099 初始值设定项不是常量）。
 *   用法：lv_color_hex(TILE_JOY_HEX) */
#define TILE_JOY_HEX     0x1F7A5E
#define TILE_LORA_HEX    0x2B5FA8
#define TILE_BATT_HEX    0x2E7D46
#define TILE_SET_HEX     0x5A5478
#define TILE_WIDGET_HEX  0x8A5A2B
#define TILE_ABOUT_HEX   0x8A3550

/* ============================ 尺寸 ============================ */

/** 状态栏高度。手机式的常驻顶栏：返回键 + 标题 + 电池 */
#define UI_STATUS_H     26

/** 控制中心面板高度。留 320-300=20px 让下面的内容露一点，像手机那样 */
#define UI_CC_H         300

/** 下拉手势的热区高度（屏幕最顶上这一条，透明但能接手势） */
#define UI_HOT_H        26

/** 桌面图标 */
#define UI_TILE_W       92
#define UI_TILE_H       92
#define UI_TILE_R       22     /**< 圆角 */

#endif /* __UI_THEME_H__ */
