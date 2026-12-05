/**
  ******************************************************************************
  * @file    ui_home.c
  * @brief   桌面实现 —— 3x2 的图标网格
  *
  *  ┌──────────────────────────────────────┐
  *  │  状态栏（导航层画的，不在本文件）      │
  *  │                                      │
  *  │   ┌────┐   ┌────┐   ┌────┐          │
  *  │   │ 🚗 │   │ 📶 │   │ 🔋 │          │
  *  │   └────┘   └────┘   └────┘          │
  *  │    摇杆      无线      电池           │
  *  │   ┌────┐   ┌────┐   ┌────┐          │
  *  │   │ ⚙  │   │ ☰  │   │ 📄 │          │
  *  │   └────┘   └────┘   └────┘          │
  *  │    设置      控件      关于           │
  *  └──────────────────────────────────────┘
  *
  *  图标用的是 LVGL 内置符号（LV_SYMBOL_*），它们落在 Unicode 私有区
  *  U+F001 起，**中文字体里没有这些字形**，所以图标标签必须单独用
  *  montserrat_28（见 ui_use_icon()），而图标下面的文字用中文字体。
  ******************************************************************************
  */
#include "ui_home.h"
#include "ui_widgets.h"
#include "ui_theme.h"
#include "ui.h"             /* ui_open_app() */

/* ============================ 布局参数 ============================ */

#define GRID_COLS   3
#define CELL_W      120
#define CELL_H      126
#define GRID_X      ((480 - (GRID_COLS * CELL_W)) / 2)      /* = 60 */
#define GRID_Y      (UI_STATUS_H + 18)                      /* = 44 */

/* ============================ 图标表 ============================ */

typedef struct {
    ui_app_id_t id;
    const char *symbol;     /* LV_SYMBOL_xxx，用图标字体画 */
    const char *name;       /* 中文名，用中文字体画 */
    uint32_t    color;      /* 0xRRGGBB —— 见 ui_theme.h 的说明：
                               lv_color_hex() 是函数，不能用在静态初始化里，
                               所以这里存裸值，建对象时才转成 lv_color_t */
    lv_obj_t *  tile;       /* 建出来之后回填，供以后刷新用 */
} home_item_t;

static home_item_t s_items[] = {
    { UI_APP_JOY,      LV_SYMBOL_DRIVE,       "摇杆", TILE_JOY_HEX,    NULL },
    { UI_APP_LORA,     LV_SYMBOL_WIFI,        "无线", TILE_LORA_HEX,   NULL },
    { UI_APP_BATT,     LV_SYMBOL_BATTERY_3,   "电池", TILE_BATT_HEX,   NULL },
    { UI_APP_SETTINGS, LV_SYMBOL_SETTINGS,    "设置", TILE_SET_HEX,    NULL },
    { UI_APP_WIDGETS,  LV_SYMBOL_LIST,        "控件", TILE_WIDGET_HEX, NULL },
    { UI_APP_ABOUT,    LV_SYMBOL_FILE,        "关于", TILE_ABOUT_HEX,  NULL },
};

#define HOME_ITEM_N   (sizeof(s_items) / sizeof(s_items[0]))

/* ============================ 焦点 ============================
 * 摇杆2 用这个下标选中图标。触摸点图标不会改它，
 * 这样"手点一个、摇杆按键又打开另一个"的混乱不会发生 ——
 * 反过来也一样，摇杆按键永远打开的是那个白框里的。 */

static int32_t s_focus;

/** 把白框画到当前焦点上 */
static void home_apply_focus(void)
{
    uint32_t i;

    for (i = 0; i < HOME_ITEM_N; i++) {
        lv_obj_t * tile = s_items[i].tile;

        if (tile == NULL) {
            continue;               /* 还没建出来 */
        }

        if ((int32_t)i == s_focus) {
            lv_obj_set_style_border_width(tile, 4, 0);
            lv_obj_set_style_border_color(tile, lv_color_white(), 0);
            lv_obj_set_style_border_opa(tile, LV_OPA_COVER, 0);
        } else {
            lv_obj_set_style_border_width(tile, 0, 0);
        }
    }
}

/* ============================ 事件 ============================ */

/** 点击图标 -> 打开对应的 app */
static void tile_click_cb(lv_event_t * e)
{
    home_item_t * it = (home_item_t *)lv_event_get_user_data(e);

    if (it != NULL) {
        ui_open_app(it->id);
    }
}

/* ============================ 构建 ============================ */

void ui_home_build(lv_obj_t * parent)
{
    uint32_t i;

    for (i = 0; i < HOME_ITEM_N; i++) {
        home_item_t * it = &s_items[i];
        int32_t col = (int32_t)(i % GRID_COLS);
        int32_t row = (int32_t)(i / GRID_COLS);
        int32_t cx  = GRID_X + col * CELL_W;
        int32_t cy  = GRID_Y + row * CELL_H;
        lv_obj_t * tile;
        lv_obj_t * icon;
        lv_obj_t * name;

        /* ---- 图标底板：圆角方块 ---- */
        tile = lv_obj_create(parent);
        lv_obj_set_size(tile, UI_TILE_W, UI_TILE_H);
        lv_obj_set_pos(tile, cx + (CELL_W - UI_TILE_W) / 2, cy);
        lv_obj_set_style_bg_color(tile, lv_color_hex(it->color), 0);
        lv_obj_set_style_border_width(tile, 0, 0);
        lv_obj_set_style_radius(tile, UI_TILE_R, 0);
        lv_obj_set_style_pad_all(tile, 0, 0);
        lv_obj_clear_flag(tile, LV_OBJ_FLAG_SCROLLABLE);

        /* 按下时半透明，做出"按下去"的手感。
           不用缩放的动画，因为缩放会重算布局，这种小屏上划不来。 */
        lv_obj_set_style_bg_opa(tile, LV_OPA_60, LV_STATE_PRESSED);

        lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(tile, tile_click_cb, LV_EVENT_CLICKED, it);

        it->tile = tile;

        /* ---- 中间的符号 ---- */
        icon = lv_label_create(tile);
        lv_label_set_text(icon, it->symbol);
        ui_use_icon(icon);                      /* montserrat_28，不是中文字体！ */
        lv_obj_set_style_text_color(icon, lv_color_white(), 0);
        lv_obj_center(icon);

        /* ---- 图标下面的名字 ---- */
        name = lv_label_create(parent);
        lv_label_set_text(name, it->name);
        ui_use_cjk(name);
        lv_obj_set_style_text_color(name, COL_TEXT, 0);
        lv_obj_align_to(name, tile, LV_ALIGN_OUT_BOTTOM_MID, 0, 4);
    }

    s_focus = 0;
    home_apply_focus();
}

void ui_home_update(void)
{
    /* 桌面是静态的，没有要刷新的东西。
       留这个空函数是为了让导航层对每一页的处理保持一致。 */
}

/* ============================ 摇杆导航 ============================ */

int32_t ui_home_get_focus(void)
{
    return s_focus;
}

void ui_home_move_focus(int dx, int dy)
{
    /* 网格是 3 列 x 2 行，行数按实际图标数算出来，
       以后加/减图标不用改这里。 */
    const int32_t cols = GRID_COLS;
    const int32_t rows = ((int32_t)HOME_ITEM_N + GRID_COLS - 1) / GRID_COLS;
    int32_t col = s_focus % cols;
    int32_t row = s_focus / cols;

    /* 环回：先加再取模，注意 C 的 % 对负数返回负值，所以要多加一次模数 */
    col = ((col + dx) % cols + cols) % cols;
    row = ((row + dy) % rows + rows) % rows;

    s_focus = row * cols + col;

    /* 图标数不是列数整数倍时最后一行会有空位，夹一下 */
    if (s_focus >= (int32_t)HOME_ITEM_N) {
        s_focus = (int32_t)HOME_ITEM_N - 1;
    }

    home_apply_focus();
}

void ui_home_set_focus(int32_t idx)
{
    if (idx < 0) {
        idx = 0;
    }
    if (idx >= (int32_t)HOME_ITEM_N) {
        idx = (int32_t)HOME_ITEM_N - 1;
    }

    s_focus = idx;
    home_apply_focus();
}

void ui_home_activate(void)
{
    if (s_focus >= 0 && s_focus < (int32_t)HOME_ITEM_N) {
        ui_open_app(s_items[s_focus].id);
    }
}
