/**
  ******************************************************************************
  * @file    ui_widgets.h
  * @brief   界面层的可复用零件
  *
  *  界面层（ui*.c）零硬件依赖，PC 模拟器和板子共用。
  ******************************************************************************
  */
#ifndef __UI_WIDGETS_H__
#define __UI_WIDGETS_H__

#include "lvgl.h"
#include "ui_theme.h"

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================ 字体 ============================ */

/** 用中文字体（lv_font_ui_16，由 tools/lvgl_font_gen.py 生成） */
void ui_use_cjk(lv_obj_t * o);

/** 用大号图标字体（montserrat_28，含 LV_SYMBOL_* 字形）。
 *  中文一定要用 ui_use_cjk()，图标才用这个 —— 两套字形不通用。 */
void ui_use_icon(lv_obj_t * o);

/** 小号图标字体（montserrat_14），状态栏那种小地方用 */
void ui_use_icon_small(lv_obj_t * o);

/* ============================ 通用零件 ============================ */

/** 建一个标签并摆到 (x, y)。parent 的 padding 会算进坐标系。 */
lv_obj_t * ui_label(lv_obj_t * parent, const char * text,
                    lv_color_t color, int32_t x, int32_t y);

/** 建一个卡片（圆角矩形，无边框，不滚动） */
lv_obj_t * ui_panel(lv_obj_t * parent, int32_t w, int32_t h,
                    lv_color_t bg, int32_t radius);

/** 建一个铺满 parent 的透明容器，用来当分页的"页"。
 *  建出来默认是隐藏的，由导航层决定显示哪一页。 */
lv_obj_t * ui_page(lv_obj_t * parent, lv_color_t bg);

/* ============================ 电池图标 ============================
 *
 *  画法：三个对象叠出来
 *
 *      ┌──────────────┐
 *      │ ███████  94% │▮      body : 圆角矩形 + 边框，背景透明
 *      └──────────────┘        nub  : 右边一个小方块当正极头
 *                              fill : body 内部的填充条，宽度随电量变
 *                              lbl  : 居中盖在最上面的百分比文字（可选）
 *
 *  填充条用半透明，这样白色文字压上去任何背景都看得清。
 *  颜色按电量分三档：>=50% 绿、>=20% 琥珀、更低红（文字也变红）。
 */
typedef struct {
    lv_obj_t * fill;        /**< 填充条对象 */
    lv_obj_t * lbl;         /**< 百分比文字（with_text=false 时为 NULL） */
    int32_t    inner_w;     /**< 填充条满格宽度（内部算好） */
} ui_batt_t;

/**
  * @brief  建一个电池图标。
  * @param  w,h        外框尺寸（状态栏里用小尺寸，页面里用大尺寸）
  * @param  with_text  true = 框内显示百分比文字
  * @param  out        输出句柄，后面用 ui_batt_update() 刷新
  * @retval 外框对象
  */
lv_obj_t * ui_batt_create(lv_obj_t * parent, int32_t x, int32_t y,
                          int32_t w, int32_t h, bool with_text, ui_batt_t * out);

/** 按电量百分比刷新电池图标（含颜色分档） */
void ui_batt_update(ui_batt_t * b, uint8_t pct);

/* ============================ 格式化 ============================ */

/** 把毫伏格式化成 "7.42 V" */
void ui_fmt_volt(char * buf, size_t n, uint16_t mv);

#ifdef __cplusplus
}
#endif

#endif /* __UI_WIDGETS_H__ */
