/**
  ******************************************************************************
  * @file    ui_home.h
  * @brief   桌面（图标网格）—— 手机式的 app 入口
  *
  *  支持两种操作方式：
  *      触摸        直接点图标
  *      摇杆2       方向推 -> 移动选中框，按键 -> 打开选中项
  *
  *  摇杆的数据来自契约层 g_app（见 app_data.h），所以本文件依然是
  *  **零硬件依赖**的，PC 模拟器跑的是同一份代码。
  ******************************************************************************
  */
#ifndef __UI_HOME_H__
#define __UI_HOME_H__

#include "lvgl.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 在 parent 里建出桌面。parent 通常是导航层的"页容器"。 */
void ui_home_build(lv_obj_t * parent);

/** 桌面没有动态数据，这个函数是空的 —— 留着是为了让导航层
 *  对"每一页"的刷新调用长得一样。 */
void ui_home_update(void);

/* ============================ 摇杆导航 ============================ */

/**
  * @brief  移动选中焦点。
  * @param  dx  -1 左 / 0 / +1 右
  * @param  dy  -1 上 / 0 / +1 下
  * @note   越界会**环回**（从最右推到最左、从下排推回上排）。
  *         手机桌面上一般也是这个手感。
  */
void ui_home_move_focus(int dx, int dy);

/**
  * @brief  直接把焦点设到某个下标（超出范围会夹到边界）。
  *
  *  摇杆的"连推两下"手势用它把焦点**精确还原**。
  *  不能用 move_focus() 反着挪一格来代替 —— 第一次推有可能
  *  因为控制中心开着而根本没移动，反着挪就会凭空多挪一格，
  *  每做一次手势焦点就漂一格。
  */
void ui_home_set_focus(int32_t idx);

/** 打开当前选中的那个 app（摇杆2 的按键调用） */
void ui_home_activate(void);

/** 当前选中的下标，调试用 */
int32_t ui_home_get_focus(void);

#ifdef __cplusplus
}
#endif

#endif /* __UI_HOME_H__ */
