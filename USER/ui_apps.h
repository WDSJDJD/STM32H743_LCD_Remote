/**
  ******************************************************************************
  * @file    ui_apps.h
  * @brief   所有 app 页面的构建与刷新
  *
  *  桌面点图标 -> 导航层（ui.c）调 ui_apps_show(id) -> 这里切换显示哪一页
  *
  *  页面清单（对应桌面的 6 个图标）：
  *      摇杆   两个摇杆可视化 + 数值 + 按钮指示灯 + ADC 原始值
  *      无线   LLCC68 状态 / RSSI / SNR / 收发计数 / 最近消息
  *      电池   大号电池图标 + 电压 + 原始 ADC
  *      设置   背光亮度滑条 + 系统信息
  *      控件   LVGL 控件演示（开关/按钮/滑条/坐标/运行时间）
  *      关于   版本与硬件信息
  ******************************************************************************
  */
#ifndef __UI_APPS_H__
#define __UI_APPS_H__

#include "lvgl.h"
#include "ui.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 在 parent（页容器）里把所有 app 页面都建出来，默认全部隐藏。
 *  一次性建好、之后只切显隐 —— 切页时不会掉帧，代价是启动时多花点时间。 */
void ui_apps_build(lv_obj_t * parent);

/** 只显示 id 对应的那一页，其它全部隐藏 */
void ui_apps_show(ui_app_id_t id);

/** 刷新当前显示的那一页（收起不显示的不刷，省 CPU） */
void ui_apps_update(void);

/** 外部改亮度时，让"设置"页里的滑条跟着动（不会反向触发回调） */
void ui_apps_sync_backlight(uint8_t pct);

#ifdef __cplusplus
}
#endif

#endif /* __UI_APPS_H__ */
