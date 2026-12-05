/**
  ******************************************************************************
  * @file    ui_ctrlcenter.h
  * @brief   下拉控制中心（像手机那样从顶部滑出来）
  *
  *  ── 组成 ──
  *      ui_ctrlcenter.c 自己建三层：
  *          wrap   满屏透明容器，收起时整个 HIDDEN（隐藏的对象不接收触摸）
  *          dim    全屏半透明黑遮罩，点击它关闭控制中心
  *          panel  480 x UI_CC_H 的面板，从屏幕上方滑下来
  *
  *  ── 手势 ──
  *      下拉：由导航层（ui.c）的顶部热区驱动 —— 调 ui_cc_set_offset()
  *      上推：面板自己处理（在本文件里），可以把它推回去
  *
  *  ── 偏移量的约定 ──
  *      pull = 0          收起（面板在屏幕外，y = -UI_CC_H）
  *      pull = UI_CC_H    完全展开（y = 0）
  *      中间值           跟手拖到一半
  ******************************************************************************
  */
#ifndef __UI_CTRL_CENTER_H__
#define __UI_CTRL_CENTER_H__

#include "lvgl.h"

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 在 parent（通常是屏幕）里建出控制中心的三个对象。初始是收起的。 */
void ui_cc_build(lv_obj_t * parent);

/** 直接设置拉出程度，0 = 收起，UI_CC_H = 全开。
 *  拖动过程中每帧调用它，会跟手移动。 */
void ui_cc_set_offset(int32_t pull);

/** 当前拉出程度 */
int32_t ui_cc_get_offset(void);

/** 带动画地开到 open 指定的状态 */
void ui_cc_set_open(bool open);

/** 立刻停掉正在跑的开关动画。
 *  手指按下时要调它，否则动画会和你抢控制权，拖起来一顿一顿的。 */
void ui_cc_stop_anim(void);

/** 当前是否处于展开状态 */
bool ui_cc_is_open(void);

/** 周期刷新里面的实时数据（电池 / 无线状态 / 摇杆） */
void ui_cc_update(void);

/** 外部改变亮度时，让控制中心里的滑条跟着动（不会反向触发回调） */
void ui_cc_sync_backlight(uint8_t pct);

#ifdef __cplusplus
}
#endif

#endif /* __UI_CTRL_CENTER_H__ */
