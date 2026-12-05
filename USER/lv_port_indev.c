/**
 ******************************************************************************
 * @file    lv_port_indev.c
 * @brief   LVGL v9 input port for Goodix GT1151 capacitive touch (I2C).
 *
 *  LVGL 默认每 30ms 左右读一次输入设备，这里每次读会走 1~2 次 I2C 事务
 *  （读状态寄存器 + 读坐标 + 清状态），400kHz 下 < 0.5ms，完全够用。
 *  如果嫌占 CPU，可以接 CTP_INT(PB2) 的 EXTI，用标志位决定是否真的去读。
 ******************************************************************************
 */
#include "lvgl.h"
#include "touch.h"

static void touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    /* 保留最后一次有效坐标。
       注意：GT_Read() 返回 0 时不会写 ts.x / ts.y，
       如果直接用 ts 会送出未初始化的栈垃圾，LVGL 会拿它判断"点在哪个控件上"。 */
    static uint16_t last_x = 0;
    static uint16_t last_y = 0;

    TouchState ts;

    (void)indev;

    if (GT_Read(&ts) && ts.pressed) {
        last_x = ts.x;
        last_y = ts.y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }

    /* 松开时也要给出最后坐标（LVGL 靠它决定点击落在哪个控件上） */
    data->point.x = last_x;
    data->point.y = last_y;
}

void lv_port_indev_init(void)
{
    lv_indev_t *indev = lv_indev_create();

    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read_cb);
}
