/**
  ******************************************************************************
  * @file    ui.c
  * @brief   界面层导航框架 —— 手机式的桌面 / app 切换 / 顶部下拉手势
  *
  *  ── 对象树（创建顺序 = 从下往上的叠放顺序）──
  *
  *      lv_screen_active()
  *        ├─ s_page_root      满屏透明容器，装所有"页"
  *        │    ├─ s_home_page      桌面（3x2 图标）
  *        │    └─ 6 个 app 页      （ui_apps.c 建的，默认全隐藏）
  *        ├─ s_status         状态栏：返回键 + 标题 + 电池（常驻）
  *        ├─ s_hot            顶部手势热区（透明，只负责接下拉）
  *        └─ 控制中心          满屏 wrap，收起时隐藏（最上层）
  *
  *      ★ 热区故意**避开左边 60px** —— 那里是返回键，
  *        不然返回键会被热区挡住点不动。
  *
  *  ── 下拉手势 ──
  *      手指在顶部按下 -> 拉出量跟着手指走（ui_cc_set_offset）
  *      松手          -> 过半就自动开到底，否则弹回去（ui_cc_set_open）
  *      面板上往上推  -> 由 ui_ctrlcenter.c 自己处理
  *      点遮罩        -> 关闭
  *
  *  ★ 零硬件依赖：见 ui.h 的说明。
  ******************************************************************************
  */
#include "ui.h"
#include "ui_theme.h"
#include "ui_widgets.h"
#include "ui_home.h"
#include "ui_apps.h"
#include "ui_ctrlcenter.h"
#include "app_data.h"       /* g_app —— 契约层 */

/* ============================ 私有状态 ============================ */

static lv_obj_t * s_page_root;
static lv_obj_t * s_home_page;

static lv_obj_t * s_status;
static lv_obj_t * s_btn_back;
static lv_obj_t * s_lbl_title;
static lv_obj_t * s_lbl_batt_pct;
static ui_batt_t  s_status_batt;

static lv_obj_t * s_hot;

static uint32_t   s_start_idx;          /* ui_set_start_tab() 传进来的 */

/* 背光：界面层维护的"唯一真相" */
static uint8_t           s_bl_pct = 60U;
static ui_backlight_cb_t s_bl_cb;

/* 每个 app 在状态栏上显示的名字，顺序同 ui_app_id_t */
static const char * const s_titles[UI_APP_COUNT] = {
    "摇杆", "无线", "电池", "设置", "控件演示", "关于",
};

/* ============================ 背光 ============================ */

void ui_set_backlight_cb(ui_backlight_cb_t cb)
{
    s_bl_cb = cb;
}

uint8_t ui_get_backlight(void)
{
    return s_bl_pct;
}

void ui_set_backlight(uint8_t pct)
{
    if (pct > 100U) {
        pct = 100U;
    }

    s_bl_pct = pct;

    /* 1. 真正去调硬件（PC 模拟器没注册回调，这里是空的） */
    if (s_bl_cb != NULL) {
        s_bl_cb(pct);
    }

    /* 2. 同步两个滑条。它们各自的回调里有防反馈环的标志，
          所以这里不会又绕回来。 */
    ui_cc_sync_backlight(pct);
    ui_apps_sync_backlight(pct);
}

/* ============================ 导航 ============================ */

int ui_is_home(void)
{
    return ((s_home_page != NULL) &&
            (!lv_obj_has_flag(s_home_page, LV_OBJ_FLAG_HIDDEN))) ? 1 : 0;
}

void ui_go_home(void)
{
    ui_apps_show(UI_APP_COUNT);                     /* 哨兵值：所有 app 页隐藏 */
    lv_obj_clear_flag(s_home_page, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_flag(s_btn_back, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_lbl_title, "主屏幕");
    lv_obj_set_pos(s_lbl_title, 12, 4);
}

void ui_open_app(ui_app_id_t id)
{
    if (id >= UI_APP_COUNT) {
        return;
    }

    lv_obj_add_flag(s_home_page, LV_OBJ_FLAG_HIDDEN);
    ui_apps_show(id);

    lv_obj_clear_flag(s_btn_back, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_lbl_title, s_titles[id]);
    lv_obj_set_pos(s_lbl_title, 56, 4);
}

static void back_btn_cb(lv_event_t * e)
{
    (void)e;
    ui_go_home();
}

/* ============================ 状态栏 ============================ */

static void build_status(lv_obj_t * parent)
{
    lv_obj_t * lbl;

    s_status = lv_obj_create(parent);
    lv_obj_set_size(s_status, LV_PCT(100), UI_STATUS_H);
    lv_obj_set_pos(s_status, 0, 0);
    lv_obj_set_style_bg_color(s_status, COL_STATUS, 0);
    lv_obj_set_style_bg_opa(s_status, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_status, 0, 0);
    lv_obj_set_style_radius(s_status, 0, 0);
    lv_obj_set_style_pad_all(s_status, 0, 0);
    lv_obj_clear_flag(s_status, LV_OBJ_FLAG_SCROLLABLE);

    /* ---- 返回键（在桌面上时隐藏）---- */
    s_btn_back = lv_button_create(s_status);
    lv_obj_set_size(s_btn_back, 44, 20);
    lv_obj_set_pos(s_btn_back, 4, 3);
    lv_obj_set_style_bg_color(s_btn_back, COL_PANEL2, 0);
    lv_obj_set_style_radius(s_btn_back, 8, 0);
    lv_obj_set_style_shadow_width(s_btn_back, 0, 0);
    lv_obj_add_event_cb(s_btn_back, back_btn_cb, LV_EVENT_CLICKED, NULL);

    lbl = lv_label_create(s_btn_back);
    lv_label_set_text(lbl, LV_SYMBOL_LEFT);
    ui_use_icon_small(lbl);
    lv_obj_center(lbl);

    /* ---- 标题 ---- */
    s_lbl_title = ui_label(s_status, "主屏幕", COL_TEXT, 12, 4);

    /* ---- 右侧：电量百分比 + 小电池 ----
       电池的正极头是按绝对坐标摆的独立对象，
       所以这里不能用 lv_obj_align 右对齐（那样头不会跟着走），
       直接算好 x 坐标最稳。 */
    s_lbl_batt_pct = ui_label(s_status, "0%", COL_TEXT, 378, 4);

    (void)ui_batt_create(s_status, 425, 5, 40, 16, false, &s_status_batt);
}

/* ============================ 顶部下拉手势 ============================ */

/** 按下瞬间的拉出量，用来区分"点一下"和"拖一下" */
static int32_t s_press_pull;

static void hot_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);

    switch (code) {
    case LV_EVENT_PRESSED:
        /* 手指一按下就停掉自动动画，否则会跟手指抢控制权 */
        ui_cc_stop_anim();
        s_press_pull = ui_cc_get_offset();
        break;

    case LV_EVENT_PRESSING: {
        lv_indev_t * indev = lv_indev_active();

        if (indev != NULL) {
            lv_point_t v;

            /* 拿"自上次事件以来的位移"是 LVGL 里做跟手拖拽的标准写法：
               它天然处理了手指移出对象、事件被别的对象接走等情况。 */
            lv_indev_get_vect(indev, &v);
            ui_cc_set_offset(ui_cc_get_offset() + v.y);
        }
        break;
    }

    case LV_EVENT_CLICKED:
        /* 点一下状态栏也能开关控制中心 —— 下拉手势之外的另一条路，
           手机上两种操作都支持。
           判据：拉出量从头到尾没变过，说明是"点"不是"拖"。 */
        if (ui_cc_get_offset() == s_press_pull) {
            ui_cc_set_open(!ui_cc_is_open());
        }
        break;

    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        /* 拉过三分之一就自动开到底，否则弹回去 */
        ui_cc_set_open(ui_cc_get_offset() > (UI_CC_H / 3));
        break;

    default:
        break;
    }
}

static void build_hot_zone(lv_obj_t * parent)
{
    s_hot = lv_obj_create(parent);

    /* 左边 60px 留给返回键，不然热区会把它挡住 */
    lv_obj_set_size(s_hot, 480 - 60, UI_STATUS_H);
    lv_obj_set_pos(s_hot, 60, 0);
    lv_obj_set_style_bg_opa(s_hot, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_hot, 0, 0);
    lv_obj_set_style_radius(s_hot, 0, 0);
    lv_obj_set_style_pad_all(s_hot, 0, 0);
    lv_obj_clear_flag(s_hot, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_hot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_hot, hot_cb, LV_EVENT_ALL, NULL);
}

/* ============================ 摇杆2 导航 ============================
 *
 *  ── 操作方式 ──
 *      摇杆2 方向推    桌面：移动选中框（白框）
 *      摇杆2 按键      桌面：进入选中的功能；功能里：退出回桌面；
 *                      控制中心开着：先关掉控制中心
 *      摇杆2 快下推2次  弹出控制中心
 *      摇杆2 快上推2次  收起控制中心
 *
 *  ── 为什么放在界面层 ──
 *      摇杆数据走的是契约层 g_app（app_data.h），界面层读它不违规。
 *      所以这段逻辑在 PC 模拟器上跑的是同一份代码，不用上板就能调。
 *
 *  ── 轮询周期 ──
 *      30ms 单独一个定时器，比界面刷新的 100ms 快得多 ——
 *      "快速推两下"每次只持续一两百毫秒，100ms 采样会直接漏掉。
 *      好在这段只有几十条指令，几乎不吃 CPU。
 */

#define NAV_PUSH        55      /* 推到这个绝对值以上才算"推了" */
#define NAV_RELEASE     25      /* 回到这个范围内才算"回中" */
#define NAV_REPEAT_MS   280     /* 一直推着不放时，隔多久重复一次 */
#define NAV_FLICK_MS    500     /* 两次推的间隔小于它才算"连推两下" */

typedef enum {
    NAV_NONE = 0,
    NAV_UP,
    NAV_DOWN,
    NAV_LEFT,
    NAV_RIGHT
} nav_dir_t;

static uint8_t   s_nav_btn_prev;    /* 上一拍的按键，用来找"刚按下"的边沿 */
static uint8_t   s_nav_armed = 1U;  /* 摇杆是否已回中，防止一次推被数很多次 */
static uint32_t  s_nav_repeat;      /* 下次允许重复的时间戳 */
static nav_dir_t s_nav_last;        /* 上一次推的方向 */
static uint32_t  s_nav_last_ms;     /* 上一次推的时间戳 */
static uint8_t   s_nav_count;       /* 同方向连续推了几次（用于双击判定） */
static int32_t   s_nav_focus_save;  /* 这一轮推开始时的焦点位置 */
static uint8_t   s_nav_focus_valid; /* 上面那个值有效吗 */

/** 读摇杆2 当前推到了哪个方向。
 *  注意界面坐标是 **+Y = 上**（和真实摇杆一致），
 *  换算在 app_rtos_task.c 的 joy_apply_orientation() 里已经做完了。 */
static nav_dir_t nav_read_dir(void)
{
    int16_t x = g_app.joy2_x;
    int16_t y = g_app.joy2_y;

    if (y >=  NAV_PUSH) { return NAV_UP;    }
    if (y <= -NAV_PUSH) { return NAV_DOWN;  }
    if (x <= -NAV_PUSH) { return NAV_LEFT;  }
    if (x >=  NAV_PUSH) { return NAV_RIGHT; }

    return NAV_NONE;
}

/** 摇杆是否已经回到中位附近（只有回中过，下一次推才算新的一次） */
static int nav_is_centered(void)
{
    return ((g_app.joy2_x > -NAV_RELEASE) && (g_app.joy2_x < NAV_RELEASE) &&
            (g_app.joy2_y > -NAV_RELEASE) && (g_app.joy2_y < NAV_RELEASE)) ? 1 : 0;
}

/** 单次推方向：移动选中框（只在桌面、且控制中心收起时有效） */
static void nav_apply_dir(nav_dir_t dir)
{
    if (!ui_is_home() || ui_cc_is_open()) {
        return;                 /* 控制中心开着时摇杆不动焦点，避免误操作 */
    }

    switch (dir) {
    case NAV_UP:    ui_home_move_focus(0, -1);  break;
    case NAV_DOWN:  ui_home_move_focus(0, +1);  break;
    case NAV_LEFT:  ui_home_move_focus(-1, 0);  break;
    case NAV_RIGHT: ui_home_move_focus(+1, 0);  break;
    default:                                    break;
    }
}

/**
  * @brief  处理"刚开始推"这一下。
  * @retval 1 = 判定为连推两下并已消费掉（调用方不要再当单击处理）
  *
  *  只有上/下参与连击判定 —— 左右推只用来移动焦点。
  */
static int nav_on_push(nav_dir_t dir, uint32_t now)
{
    if ((dir != NAV_UP) && (dir != NAV_DOWN)) {
        s_nav_last    = dir;
        s_nav_last_ms = now;
        s_nav_count   = 0U;
        return 0;
    }

    if ((dir == s_nav_last) && ((uint32_t)(now - s_nav_last_ms) < NAV_FLICK_MS)) {
        s_nav_count++;
    } else {
        s_nav_count = 1U;

        /* 新的一轮推开始：记下现在的焦点位置。
           万一这一轮凑成"连推两下"，就还原到这里。 */
        s_nav_focus_save  = ui_home_get_focus();
        s_nav_focus_valid = 1U;
    }

    s_nav_last    = dir;
    s_nav_last_ms = now;

    if (s_nav_count < 2U) {
        return 0;
    }

    /* ---- 连推两下 ----
       把第一次单击造成的焦点移动**精确还原**（而不是反着挪一格）：
       第一次推有可能因为控制中心开着而根本没移动过焦点，
       反着挪就会凭空多挪一格，每做一次手势就漂一格。 */
    s_nav_count = 0U;

    if ((s_nav_focus_valid != 0U) && (ui_is_home() != 0)) {
        ui_home_set_focus(s_nav_focus_save);
    }
    s_nav_focus_valid = 0U;

    ui_cc_set_open(dir == NAV_DOWN);

    return 1;
}

/** 摇杆2 的按键按下（下降沿触发一次） */
static void nav_on_button(void)
{
    if (ui_cc_is_open()) {
        ui_cc_set_open(false);      /* 控制中心开着 -> 先关掉 */
    } else if (ui_is_home()) {
        ui_home_activate();         /* 桌面 -> 进入选中的功能 */
    } else {
        ui_go_home();               /* 功能里 -> 退出回桌面 */
    }
}

static void nav_poll_cb(lv_timer_t * t)
{
    uint32_t  now = lv_tick_get();
    nav_dir_t dir;
    uint8_t   btn_now;

    (void)t;

    /* ---------- 1. 按键：找"刚按下"的边沿 ---------- */
    btn_now = ((g_app.btn_mask & APP_BTN_JOY2) != 0U) ? 1U : 0U;

    if ((btn_now != 0U) && (s_nav_btn_prev == 0U)) {
        nav_on_button();
    }
    s_nav_btn_prev = btn_now;

    /* ---------- 2. 方向 ---------- */
    dir = nav_read_dir();

    if (dir == NAV_NONE) {
        if (nav_is_centered()) {
            s_nav_armed = 1U;       /* 回中 -> 重新武装，下一次推才算新的一次 */
        }
        return;
    }

    if (s_nav_armed != 0U) {
        s_nav_armed  = 0U;
        s_nav_repeat = now + NAV_REPEAT_MS;

        if (nav_on_push(dir, now) != 0) {
            return;                 /* 被当成连推两下消费了 */
        }
        nav_apply_dir(dir);
    } else if ((int32_t)(now - s_nav_repeat) >= 0) {
        /* 一直推着不放 -> 隔 NAV_REPEAT_MS 重复一次。
           重复**不**计入连击计数，否则按住不放会被误判成连推。 */
        s_nav_repeat = now + NAV_REPEAT_MS;
        nav_apply_dir(dir);
    }
}

/* ============================ 周期刷新 ============================ */

static void tick_cb(lv_timer_t * t)
{
    (void)t;

    /* 当前显示的 app 页 */
    ui_apps_update();

    /* 控制中心（收起时它自己会立刻返回，不浪费 CPU） */
    ui_cc_update();

    /* 状态栏电池 */
    ui_batt_update(&s_status_batt, g_app.batt_pct);
    lv_label_set_text_fmt(s_lbl_batt_pct, "%u%%", (unsigned)g_app.batt_pct);
}

/* ============================ 初始化 ============================ */

void ui_set_start_tab(uint32_t idx)
{
    s_start_idx = idx;
}

void ui_init(void)
{
    lv_obj_t * scr = lv_screen_active();

    lv_obj_set_style_bg_color(scr, COL_BG, 0);

    /* 从干净的数据开始。板子上之后由任务往里写，模拟器上由假数据源写。 */
    app_data_init();

    /* ---- 1. 页容器：桌面 + 所有 app 页 ---- */
    s_page_root = lv_obj_create(scr);
    lv_obj_set_size(s_page_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(s_page_root, 0, 0);
    lv_obj_set_style_bg_opa(s_page_root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_page_root, 0, 0);
    lv_obj_set_style_radius(s_page_root, 0, 0);
    lv_obj_set_style_pad_all(s_page_root, 0, 0);
    lv_obj_clear_flag(s_page_root, LV_OBJ_FLAG_SCROLLABLE);

    s_home_page = ui_page(s_page_root, COL_BG);
    ui_home_build(s_home_page);

    ui_apps_build(s_page_root);

    /* ---- 2. 状态栏 ---- */
    build_status(scr);

    /* ---- 3. 顶部手势热区（要在状态栏之上）---- */
    build_hot_zone(scr);

    /* ---- 4. 控制中心（最上层，盖住一切）---- */
    ui_cc_build(scr);

    /* ---- 5. 初始页面 ---- */
    if (s_start_idx == 0U || s_start_idx > (uint32_t)UI_APP_COUNT) {
        ui_go_home();
    } else {
        ui_open_app((ui_app_id_t)(s_start_idx - 1U));
    }

    /* ---- 6. 周期刷新 ---- */

    /* 界面数据刷新：100ms 够了，摇杆数值/电池这些变化很慢 */
    lv_timer_create(tick_cb, 100, NULL);

    /* 摇杆2 导航：30ms。必须比 100ms 快 ——
       "快速推两下"每次只持续一两百毫秒，采样太慢会整个漏掉。 */
    lv_timer_create(nav_poll_cb, 30, NULL);

    /* 让滑条初值立刻生效，否则上电后要拖一下才生效 */
    ui_set_backlight(s_bl_pct);
}
