/**
  ******************************************************************************
  * @file    ui_widgets.c
  * @brief   界面层可复用零件的实现
  *
  *  ★ 零硬件依赖：只 include lvgl.h + ui_widgets.h。
  *    这里不允许出现 HAL / FreeRTOS / lcd.h。
  ******************************************************************************
  */
#include "ui_widgets.h"

/* 中文字体，由 tools/lvgl_font_gen.py 生成 */
LV_FONT_DECLARE(lv_font_ui_16);

/* ============================ 字体 ============================ */

void ui_use_cjk(lv_obj_t * o)
{
    lv_obj_set_style_text_font(o, &lv_font_ui_16, 0);
}

void ui_use_icon(lv_obj_t * o)
{
    /* montserrat_28 里带 62 个 LV_SYMBOL_* 字形（U+F001 起的私有区）。
       中文字体没有这些字形，所以图标必须单独用这个字体。 */
    lv_obj_set_style_text_font(o, &lv_font_montserrat_28, 0);
}

void ui_use_icon_small(lv_obj_t * o)
{
    lv_obj_set_style_text_font(o, &lv_font_montserrat_14, 0);
}

/* ============================ 通用零件 ============================ */

lv_obj_t * ui_label(lv_obj_t * parent, const char * text,
                    lv_color_t color, int32_t x, int32_t y)
{
    lv_obj_t * l = lv_label_create(parent);

    lv_label_set_text(l, text);
    ui_use_cjk(l);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_pos(l, x, y);

    return l;
}

lv_obj_t * ui_panel(lv_obj_t * parent, int32_t w, int32_t h,
                    lv_color_t bg, int32_t radius)
{
    lv_obj_t * p = lv_obj_create(parent);

    lv_obj_set_size(p, w, h);
    lv_obj_set_style_bg_color(p, bg, 0);
    lv_obj_set_style_border_width(p, 0, 0);
    lv_obj_set_style_radius(p, radius, 0);
    lv_obj_set_style_pad_all(p, 12, 0);
    lv_obj_clear_flag(p, LV_OBJ_FLAG_SCROLLABLE);

    return p;
}

lv_obj_t * ui_page(lv_obj_t * parent, lv_color_t bg)
{
    lv_obj_t * p = lv_obj_create(parent);

    /* 铺满 parent。用百分比而不是固定尺寸，这样以后换屏幕尺寸不用改。 */
    lv_obj_set_size(p, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(p, 0, 0);
    lv_obj_set_style_bg_color(p, bg, 0);
    lv_obj_set_style_border_width(p, 0, 0);
    lv_obj_set_style_radius(p, 0, 0);
    lv_obj_set_style_pad_all(p, 0, 0);
    lv_obj_clear_flag(p, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);     /* 由导航层决定显示哪页 */

    return p;
}

/* ============================ 电池图标 ============================ */

lv_obj_t * ui_batt_create(lv_obj_t * parent, int32_t x, int32_t y,
                          int32_t w, int32_t h, bool with_text, ui_batt_t * out)
{
    lv_obj_t * body;
    lv_obj_t * nub;
    lv_obj_t * fill;
    lv_obj_t * lbl = NULL;
    int32_t   border = (h >= 30) ? 2 : 1;
    int32_t   inset  = border + 2;              /* 填充条离外框的距离 */

    /* ---- 外框 ---- */
    body = lv_obj_create(parent);
    lv_obj_set_size(body, w, h);
    lv_obj_set_pos(body, x, y);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(body, COL_DIM, 0);
    lv_obj_set_style_border_width(body, border, 0);
    lv_obj_set_style_radius(body, h / 6, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    lv_obj_clear_flag(body, LV_OBJ_FLAG_SCROLLABLE);

    /* ---- 正极头（画在 body 外面，所以挂 parent）---- */
    nub = lv_obj_create(parent);
    lv_obj_set_size(nub, (h >= 30) ? 5 : 3, h / 2);
    lv_obj_set_pos(nub, x + w, y + (h - h / 2) / 2);
    lv_obj_set_style_bg_color(nub, COL_DIM, 0);
    lv_obj_set_style_border_width(nub, 0, 0);
    lv_obj_set_style_radius(nub, 2, 0);
    lv_obj_clear_flag(nub, LV_OBJ_FLAG_SCROLLABLE);

    /* ---- 电量填充条 ---- */
    fill = lv_obj_create(body);
    lv_obj_set_pos(fill, inset, inset);
    lv_obj_set_size(fill, 0, h - inset * 2);
    lv_obj_set_style_bg_color(fill, COL_GREEN, 0);
    lv_obj_set_style_bg_opa(fill, LV_OPA_60, 0);
    lv_obj_set_style_border_width(fill, 0, 0);
    lv_obj_set_style_radius(fill, h / 12, 0);
    lv_obj_clear_flag(fill, LV_OBJ_FLAG_SCROLLABLE);

    /* ---- 百分比文字（最后创建 -> 画在最上层）---- */
    if (with_text) {
        lbl = lv_label_create(body);
        lv_label_set_text(lbl, "0%");
        ui_use_cjk(lbl);
        lv_obj_set_style_text_color(lbl, COL_TEXT, 0);
        lv_obj_center(lbl);
    }

    if (out != NULL) {
        out->fill    = fill;
        out->lbl     = lbl;
        out->inner_w = w - inset * 2;   /* 满格宽度 */
    }

    return body;
}

void ui_batt_update(ui_batt_t * b, uint8_t pct)
{
    int32_t w;
    lv_color_t c;

    if (b == NULL || b->fill == NULL) {
        return;
    }

    if (pct > 100U) {
        pct = 100U;
    }

    w = (b->inner_w * (int32_t)pct) / 100;
    if (w < 0) { w = 0; }
    lv_obj_set_width(b->fill, w);

    if (pct >= 50U) {
        c = COL_GREEN;
    } else if (pct >= 20U) {
        c = COL_AMBER;
    } else {
        c = COL_RED;
    }

    lv_obj_set_style_bg_color(b->fill, c, 0);

    if (b->lbl != NULL) {
        lv_label_set_text_fmt(b->lbl, "%u%%", (unsigned)pct);

        /* 低电量时填充条很短甚至没有，所以文字也一起变红才看得出来 */
        lv_obj_set_style_text_color(b->lbl, (pct >= 20U) ? COL_TEXT : COL_RED, 0);
    }
}

/* ============================ 格式化 ============================ */

void ui_fmt_volt(char * buf, size_t n, uint16_t mv)
{
    lv_snprintf(buf, n, "%u.%02u V",
                (unsigned)(mv / 1000U),
                (unsigned)((mv % 1000U) / 10U));
}
