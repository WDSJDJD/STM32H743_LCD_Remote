/**
  ******************************************************************************
  * @file    ui_ctrlcenter.c
  * @brief   下拉控制中心实现
  *
  *  ┌────────────────────────────────────────────┐
  *  │  控制中心                          [🔋94%] │
  *  │                                            │
  *  │  背光亮度                                   │
  *  │  ☀ ─────────●──────────  60 %              │
  *  │                                            │
  *  │  ┌────────┐ ┌────────┐ ┌────────┐         │
  *  │  │ 无线    │ │ 信号    │ │ 电池    │         │
  *  │  │ 空闲    │ │ -87dBm │ │ 7.42V  │         │
  *  │  └────────┘ └────────┘ └────────┘         │
  *  │                                            │
  *  │  [          背光关闭          ]            │
  *  │                   ────                     │
  *  └────────────────────────────────────────────┘
  *
  *  ★ 零硬件依赖：只 include lvgl.h + ui_*.h + app_data.h（契约层）。
  ******************************************************************************
  */
#include "ui_ctrlcenter.h"
#include "ui_widgets.h"
#include "ui_theme.h"
#include "ui.h"             /* ui_get_backlight / ui_set_backlight */
#include "app_data.h"       /* g_app —— 契约层，允许读 */

/* ============================ 私有状态 ============================ */

static lv_obj_t * s_wrap;          /* 满屏容器，收起时 HIDDEN */
static lv_obj_t * s_dim;           /* 半透明遮罩 */
static lv_obj_t * s_panel;         /* 下滑面板 */

static lv_obj_t * s_slider;        /* 背光滑条 */
static lv_obj_t * s_lbl_pct;       /* 亮度百分比文字 */
static lv_obj_t * s_btn_bl;        /* "背光关闭/打开" 按钮 */
static lv_obj_t * s_lbl_bl;        /* 按钮上的字 */

static ui_batt_t  s_batt;          /* 右上角电池 */

static lv_obj_t * s_v_radio;       /* 无线状态 */
static lv_obj_t * s_v_rssi;        /* 信号强度 */
static lv_obj_t * s_v_volt;        /* 电池电压 */

static int32_t    s_pull;          /* 当前拉出量 0..UI_CC_H */

/* 防止"滑条 -> 亮度 -> 滑条"的反馈环 */
static bool       s_syncing;

/* 记下"关背光"之前的亮度，再点一次恢复 */
static uint8_t    s_bl_backup = 60U;

/* ============================ 内部：应用偏移 ============================ */

static void apply_offset(void)
{
    int32_t p = s_pull;

    if (p < 0)            { p = 0; }
    if (p > UI_CC_H)      { p = UI_CC_H; }

    s_pull = p;

    if (p <= 0) {
        /* 完全收起：整层隐藏。隐藏对象不接收触摸，底下的桌面能正常点。 */
        lv_obj_add_flag(s_wrap, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(s_wrap, LV_OBJ_FLAG_HIDDEN);

        /* 面板从屏幕上方滑进来 */
        lv_obj_set_y(s_panel, p - UI_CC_H);

        /* 遮罩的不透明度跟着拉出量走：0 -> 全透明，满 -> 约 60% 黑 */
        lv_obj_set_style_bg_opa(s_dim, (lv_opa_t)((p * LV_OPA_60) / UI_CC_H), 0);
    }
}

/* ============================ 动画 ============================ */

static void anim_exec_cb(void * var, int32_t v)
{
    (void)var;
    ui_cc_set_offset(v);
}

void ui_cc_set_offset(int32_t pull)
{
    s_pull = pull;
    apply_offset();
}

int32_t ui_cc_get_offset(void)
{
    return s_pull;
}

bool ui_cc_is_open(void)
{
    return (s_pull > (UI_CC_H / 2));
}

void ui_cc_set_open(bool open)
{
    lv_anim_t a;

    lv_anim_init(&a);
    lv_anim_set_var(&a, &s_pull);               /* 只是个非空地址，执行回调里不用它 */
    lv_anim_set_values(&a, s_pull, open ? UI_CC_H : 0);
    lv_anim_set_time(&a, 180);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, anim_exec_cb);
    lv_anim_start(&a);
}

void ui_cc_stop_anim(void)
{
    lv_anim_del(&s_pull, anim_exec_cb);
}

/* ============================ 事件 ============================ */

/** 点遮罩关闭 */
static void dim_click_cb(lv_event_t * e)
{
    (void)e;
    ui_cc_set_open(false);
}

/**
  * 面板上的拖拽：把控制中心推回去。
  *
  * 用 lv_indev_get_vect() 拿"自上次事件以来的位移"，
  * 这是 LVGL 里做跟手拖拽的标准写法 —— 比记录起始点再算差值更稳，
  * 因为它天然处理了拖动中途手指移出对象的情况。
  */
static void panel_gesture_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t * indev = lv_indev_active();

    switch (code) {
    case LV_EVENT_PRESSED:
        /* 按下时停掉正在跑的动画，否则会和你抢 */
        lv_anim_del(&s_pull, anim_exec_cb);
        break;

    case LV_EVENT_PRESSING: {
        lv_point_t v;

        if (indev == NULL) {
            break;
        }

        lv_indev_get_vect(indev, &v);
        ui_cc_set_offset(s_pull + v.y);     /* 向上拖 v.y 为负 -> 拉出量变小 */
        break;
    }

    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        /* 松手：过半就自动开到底，否则弹回去 */
        ui_cc_set_open(s_pull > (UI_CC_H / 3));
        break;

    default:
        break;
    }
}

/** 亮度滑条 */
static void slider_cb(lv_event_t * e)
{
    if (s_syncing) {
        return;                             /* 是外部同步引起的，不反向触发 */
    }

    ui_set_backlight((uint8_t)lv_slider_get_value(lv_event_get_target(e)));
}

/** 背光开关按钮：记住关之前的亮度，再点一次恢复 */
static void bl_btn_cb(lv_event_t * e)
{
    (void)e;

    if (ui_get_backlight() > 0U) {
        s_bl_backup = ui_get_backlight();
        ui_set_backlight(0);
    } else {
        ui_set_backlight((s_bl_backup > 0U) ? s_bl_backup : 60U);
    }
}

/* ============================ 状态小卡片 ============================ */

static lv_obj_t * make_card(lv_obj_t * parent, int32_t x, int32_t y,
                            int32_t w, int32_t h,
                            const char * symbol, const char * title,
                            lv_obj_t ** value_out)
{
    lv_obj_t * card = ui_panel(parent, w, h, COL_PANEL, 14);
    lv_obj_t * icon;

    lv_obj_set_pos(card, x, y);

    icon = lv_label_create(card);
    lv_label_set_text(icon, symbol);
    ui_use_icon_small(icon);
    lv_obj_set_style_text_color(icon, COL_ACCENT, 0);
    lv_obj_set_pos(icon, 0, 0);

    {
        lv_obj_t * t = lv_label_create(card);
        lv_label_set_text(t, title);
        ui_use_cjk(t);
        lv_obj_set_style_text_color(t, COL_DIM, 0);
        lv_obj_set_pos(t, 22, 2);
    }

    *value_out = lv_label_create(card);
    lv_label_set_text(*value_out, "--");
    ui_use_cjk(*value_out);
    lv_obj_set_style_text_color(*value_out, COL_TEXT, 0);
    lv_obj_set_pos(*value_out, 0, 26);

    return card;
}

/* ============================ 构建 ============================ */

void ui_cc_build(lv_obj_t * parent)
{
    lv_obj_t * hdr;
    lv_obj_t * l;
    lv_obj_t * btn;
    lv_obj_t * handle;

    s_pull   = 0;
    s_syncing = false;

    /* ---- 满屏容器（收起时整个隐藏）---- */
    s_wrap = lv_obj_create(parent);
    lv_obj_set_size(s_wrap, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(s_wrap, 0, 0);
    lv_obj_set_style_bg_opa(s_wrap, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_wrap, 0, 0);
    lv_obj_set_style_radius(s_wrap, 0, 0);
    lv_obj_set_style_pad_all(s_wrap, 0, 0);
    lv_obj_clear_flag(s_wrap, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_wrap, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_wrap, LV_OBJ_FLAG_CLICKABLE);

    /* ---- 遮罩：点击关闭 ---- */
    s_dim = lv_obj_create(s_wrap);
    lv_obj_set_size(s_dim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(s_dim, 0, 0);
    lv_obj_set_style_bg_color(s_dim, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_dim, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_dim, 0, 0);
    lv_obj_set_style_radius(s_dim, 0, 0);
    lv_obj_clear_flag(s_dim, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_dim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_dim, dim_click_cb, LV_EVENT_CLICKED, NULL);

    /* ---- 下滑面板 ---- */
    s_panel = lv_obj_create(s_wrap);
    lv_obj_set_size(s_panel, LV_PCT(100), UI_CC_H);
    lv_obj_set_pos(s_panel, 0, -UI_CC_H);
    lv_obj_set_style_bg_color(s_panel, COL_BG2, 0);
    lv_obj_set_style_border_width(s_panel, 0, 0);
    lv_obj_set_style_radius(s_panel, 0, 0);
    lv_obj_set_style_pad_all(s_panel, 0, 0);
    lv_obj_clear_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_panel, panel_gesture_cb, LV_EVENT_ALL, NULL);

    /* ---- 标题 ---- */
    hdr = lv_label_create(s_panel);
    lv_label_set_text(hdr, "控制中心");
    ui_use_cjk(hdr);
    lv_obj_set_style_text_color(hdr, COL_TEXT, 0);
    lv_obj_set_pos(hdr, 16, 10);

    /* ---- 右上角电池 ---- */
    ui_batt_create(s_panel, 480 - 16 - 78, 8, 78, 26, true, &s_batt);

    /* ---- 背光亮度 ---- */
    l = lv_label_create(s_panel);
    lv_label_set_text(l, "背光亮度");
    ui_use_cjk(l);
    lv_obj_set_style_text_color(l, COL_DIM, 0);
    lv_obj_set_pos(l, 16, 46);

    /* 太阳图标 */
    l = lv_label_create(s_panel);
    lv_label_set_text(l, LV_SYMBOL_PLUS);
    ui_use_icon_small(l);
    lv_obj_set_style_text_color(l, COL_DIM, 0);
    lv_obj_set_pos(l, 16, 72);

    s_slider = lv_slider_create(s_panel);
    lv_obj_set_size(s_slider, 380, 14);
    lv_obj_set_pos(s_slider, 38, 72);
    lv_slider_set_range(s_slider, 0, 100);
    lv_slider_set_value(s_slider, ui_get_backlight(), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_slider, COL_SUNKEN, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_slider, COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_add_event_cb(s_slider, slider_cb, LV_EVENT_VALUE_CHANGED, NULL);

    s_lbl_pct = lv_label_create(s_panel);
    lv_label_set_text(s_lbl_pct, "60 %");
    ui_use_cjk(s_lbl_pct);
    lv_obj_set_style_text_color(s_lbl_pct, COL_TEXT, 0);
    lv_obj_align_to(s_lbl_pct, s_slider, LV_ALIGN_OUT_RIGHT_MID, 8, 0);

    /* ---- 三张状态卡片 ---- */
    make_card(s_panel,  16, 112, 146, 78, LV_SYMBOL_WIFI,
              "无线", &s_v_radio);
    make_card(s_panel, 167, 112, 146, 78, LV_SYMBOL_BARS,
              "信号", &s_v_rssi);
    make_card(s_panel, 318, 112, 146, 78, LV_SYMBOL_CHARGE,
              "电池", &s_v_volt);

    /* ---- 背光开关（真的有用，不是摆设）---- */
    btn = lv_button_create(s_panel);
    lv_obj_set_size(btn, 448, 44);
    lv_obj_set_pos(btn, 16, 204);
    lv_obj_set_style_bg_color(btn, COL_PANEL2, 0);
    lv_obj_set_style_radius(btn, 14, 0);
    lv_obj_add_event_cb(btn, bl_btn_cb, LV_EVENT_CLICKED, NULL);

    s_lbl_bl = lv_label_create(btn);
    lv_label_set_text(s_lbl_bl, "背光关闭");
    ui_use_cjk(s_lbl_bl);
    lv_obj_center(s_lbl_bl);

    /* ---- 底部拖拽把手 ---- */
    handle = lv_obj_create(s_panel);
    lv_obj_set_size(handle, 72, 4);
    lv_obj_set_pos(handle, 480 / 2 - 36, UI_CC_H - 16);
    lv_obj_set_style_bg_color(handle, COL_DIM2, 0);
    lv_obj_set_style_border_width(handle, 0, 0);
    lv_obj_set_style_radius(handle, 2, 0);
    lv_obj_clear_flag(handle, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(handle, LV_OBJ_FLAG_CLICKABLE);

    ui_cc_sync_backlight(ui_get_backlight());
    apply_offset();
}

/* ============================ 刷新 ============================ */

void ui_cc_sync_backlight(uint8_t pct)
{
    if (s_slider == NULL) {
        return;
    }

    if (lv_slider_get_value(s_slider) != (int32_t)pct) {
        s_syncing = true;                   /* 压住回调，避免反馈环 */
        lv_slider_set_value(s_slider, pct, LV_ANIM_OFF);
        s_syncing = false;
    }

    lv_label_set_text_fmt(s_lbl_pct, "%u %%", (unsigned)pct);

    if (s_lbl_bl != NULL) {
        lv_label_set_text(s_lbl_bl, (pct > 0U) ? "背光关闭" : "背光打开");
        lv_obj_set_style_text_color(s_lbl_bl,
                                    (pct > 0U) ? COL_TEXT : COL_ACCENT, 0);
    }
}

void ui_cc_update(void)
{
    char buf[24];

    /* 收起的时候不用刷，省 CPU */
    if (s_wrap == NULL || lv_obj_has_flag(s_wrap, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }

    ui_batt_update(&s_batt, g_app.batt_pct);

    if (s_v_radio != NULL) {
        lv_label_set_text(s_v_radio, app_lora_state_text(g_app.lora_state));
        lv_obj_set_style_text_color(s_v_radio,
                                    (g_app.lora_state == APP_LORA_ERROR) ? COL_RED :
                                    (g_app.lora_state == APP_LORA_IDLE)  ? COL_DIM :
                                                                           COL_GREEN, 0);
    }

    if (s_v_rssi != NULL) {
        if (g_app.lora_state == APP_LORA_OFF) {
            lv_label_set_text(s_v_rssi, "-- dBm");
        } else {
            lv_label_set_text_fmt(s_v_rssi, "%d dBm", (int)g_app.rssi);
        }
    }

    if (s_v_volt != NULL) {
        if (g_app.batt_mv == 0U) {
            lv_label_set_text(s_v_volt, "-- V");
        } else {
            ui_fmt_volt(buf, sizeof(buf), g_app.batt_mv);
            lv_label_set_text(s_v_volt, buf);
        }
    }

    ui_cc_sync_backlight(ui_get_backlight());
}
