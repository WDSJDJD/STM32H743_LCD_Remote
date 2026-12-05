/**
  ******************************************************************************
  * @file    app_data_sim.c
  * @brief   PC 模拟器的"假数据源" —— 只在 sim 工程里编译
  *
  *  ── 为什么要有它 ──
  *
  *  ui.c 读的是 USER/app_data.h 里的共享结构 g_app：
  *
  *      板子:    InputTask / CommsTask ──写──> g_app ──读──> ui.c
  *      模拟器:  app_data_sim.c        ──写──> g_app ──读──> ui.c
  *
  *  有了这个假数据源，界面的摇杆动画、LoRa 状态、收到的消息全都能在 PC 上
  *  跑起来 —— 不用等 ADC / SPI / LLCC68 硬件就位，UI 可以先把布局和交互调好。
  *  等阶段 3/4 把真任务写好，板子上跑的就是同一份 ui.c，一行都不用改。
  *
  *  用 lv_timer 驱动（和 LvglTask 同一个线程），所以这里**不需要任何锁**。
  ******************************************************************************
  */
#include "lvgl.h"
#include "app_data.h"
#include "app_data_sim.h"

/* 生成数据的周期，和真板子上 InputTask 的周期保持一致 */
#define SIM_TICK_MS     50U

/* ---------------------------------------------------------------- */
/* 一个 32 点的正弦表，避免引入 <math.h> 和浮点                     */
static const int16_t SIN32[32] = {
       0,  20,  38,  56,  71,  83,  92,  98,
     100,  98,  92,  83,  71,  56,  38,  20,
       0, -20, -38, -56, -71, -83, -92, -98,
    -100, -98, -92, -83, -71, -56, -38, -20
};

static int16_t sine(uint32_t t, uint32_t step)
{
    return SIN32[(t * step) % 32U];
}

/* 简单的 LCG，省得引 <stdlib.h> 的 rand()，也让结果可复现 */
static uint32_t s_rng = 20260101U;

static int32_t rnd(int32_t n)
{
    s_rng = (s_rng * 1103515245U) + 12345U;
    return (int32_t)((s_rng >> 16) % (uint32_t)n);
}

/* ---------------------------------------------------------------- */

static const char * const FAKE_MSGS[] = {
    "NODE-01  ONLINE",
    "TEMP 24.6C  HUM 58%",
    "PING  seq=0007",
    "ACK   rssi=-87",
    "BAT  3.92V  78%",
    "JOY1 +042 -013",
    "NODE-02  LOST",
    "HELLO FROM BASE",
};
#define FAKE_MSG_COUNT  (sizeof(FAKE_MSGS) / sizeof(FAKE_MSGS[0]))

static uint32_t s_tick;          /* 已运行的 tick 数 */
static uint32_t s_msg_idx;       /* 下一条要发的假消息 */
static int32_t  s_rssi = -72;    /* 做随机游走 */
static int32_t  s_snr  = 78;     /* 单位 0.1dB */
static uint32_t s_last_phase = 0xFFFFFFFFU;

/* ----------------------------------------------------------------
 * 摇杆2 的"导航演示"剧本
 *
 * 模拟器里摇杆2 当**导航摇杆**用。平时回中，按下面这个 30 秒的循环
 * 把全部导航操作演示一遍 —— 这样你不上板就能看到功能在工作，
 * 而平时 UI 又是安静的。
 *
 * ★ 为什么不让它也走李萨如曲线：满幅 ±100 会不停越过导航阈值，
 *   焦点每秒乱跳、控制中心反复弹出，鼠标根本没法点界面。
 *
 * 一个 tick = 50ms，所以 20 tick = 1 秒。
 * 每次"推"持续 3 tick = 150ms，和真人快推一下差不多；
 * 两次推之间留了回中时间，导航层才会把第二次当成新的一次。
 * ---------------------------------------------------------------- */
static void nav_demo(uint32_t t, int16_t *x, int16_t *y, uint8_t *btn)
{
    uint32_t p = t % 600U;      /* 600 tick = 30 秒一轮 */

    *x = 0;
    *y = 0;

    if      ((p >=  40U) && (p <  43U)) { *y = -100; }   /* 下推 #1（焦点下移一格） */
    else if ((p >=  47U) && (p <  50U)) { *y = -100; }   /* 下推 #2 -> 弹出控制中心 */
    else if ((p >= 160U) && (p < 163U)) { *y =  100; }   /* 上推 #1 */
    else if ((p >= 167U) && (p < 170U)) { *y =  100; }   /* 上推 #2 -> 收起控制中心 */
    else if ((p >= 250U) && (p < 253U)) { *x =  100; }   /* 焦点右移 */
    else if ((p >= 270U) && (p < 273U)) { *x =  100; }   /* 焦点右移 */
    else if ((p >= 290U) && (p < 293U)) { *x = -100; }   /* 焦点左移 */
    else if ((p >= 320U) && (p < 345U)) { *y = -100; }   /* 长按下推 1.25s -> 连续重复 */
    else if ((p >= 440U) && (p < 443U)) { *btn |= APP_BTN_JOY2; }  /* 按键 -> 进入选中功能 */
    else if ((p >= 540U) && (p < 543U)) { *btn |= APP_BTN_JOY2; }  /* 按键 -> 退出回桌面 */
}

/* ---------------------------------------------------------------- */

static void sim_tick_cb(lv_timer_t * t)
{
    uint32_t phase;
    uint8_t  btn = 0;
    int16_t  j1x, j1y, j2x, j2y;
    uint8_t  state;

    (void)t;

    s_tick++;

    /* ---------------- 摇杆1：李萨如曲线 ----------------
       纯粹为了让"摇杆"页上的圆点动起来，不参与导航。 */
    j1x = sine(s_tick, 1);
    j1y = sine(s_tick + 8, 2);

    /* ---------------- 摇杆2：导航演示（见上面的 nav_demo()）------- */
    nav_demo(s_tick, &j2x, &j2y, &btn);

    app_joy_set(0, j1x, j1y);
    app_joy_set(1, j2x, j2y);

    /* 原始 ADC 值：中点 2048，满量程 ±(JOY_RAW_MAX/2) 的 80% */
    app_joy_set_raw(0, (uint16_t)(2048 + (j1x * 16)));
    app_joy_set_raw(1, (uint16_t)(2048 - (j1y * 16)));
    app_joy_set_raw(2, (uint16_t)(2048 + (j2x * 16)));
    app_joy_set_raw(3, (uint16_t)(2048 - (j2y * 16)));

    /* ---------------- 摇杆1 的按键 ----------------
       每 20 个 tick(1 秒) 换一次状态，做出"偶尔按下"的感觉。
       摇杆2 的按键由 nav_demo() 按剧本给。 */
    if (((s_tick / 20U) % 3U) == 0U) { btn |= APP_BTN_JOY1; }
    app_btn_set(btn);

    /* ---------------- LoRa 状态机演示 ----------------
       6 个相位循环：空闲 空闲 发送 空闲 接收 空闲 */
    phase = (s_tick / 20U) % 6U;

    switch (phase) {
    case 2:  state = APP_LORA_TX;    break;
    case 4:  state = APP_LORA_RX;    break;
    default: state = APP_LORA_IDLE;  break;
    }
    app_lora_set_state(state);

    /* 只在相位切换的那一拍计数，否则会被刷爆 */
    if (phase != s_last_phase) {
        s_last_phase = phase;
        if (phase == 2U) { app_lora_on_tx(); }
        if (phase == 4U) { app_lora_on_rx(); }
    }

    /* ---------------- 信号质量：随机游走 ---------------- */
    s_rssi += rnd(7) - 3;
    if (s_rssi < -115) { s_rssi = -115; }
    if (s_rssi > -35)  { s_rssi = -35; }

    /* SNR 跟着 RSSI 走，加一点抖动 */
    s_snr = 100 + (s_rssi + 100) + (rnd(9) - 4);
    if (s_snr < -50) { s_snr = -50; }
    if (s_snr > 120) { s_snr = 120; }

    /* ---------------- 电池 ----------------
       模仿 2S 锂电：8.4V(2925 counts) 慢慢放到 6.0V(2089 counts)，再回充。
       每 20 个 tick(1 秒) 走一步，一个完整循环 240 秒。
       这里给的是**原始 ADC 值**，换算成电压的逻辑在 app_data.c 里，
       和板子上跑的是同一份，不会两边不一致。 */
    {
        uint32_t step = (s_tick / 20U) % 240U;
        int32_t  raw;

        if (step < 120U) {
            raw = 2925 - (int32_t)((2925 - 2089) * (int32_t)step / 120);
        } else {
            raw = 2089 + (int32_t)((2925 - 2089) * (int32_t)(step - 120U) / 120);
        }

        raw += rnd(9) - 4;          /* 加一点噪声，看起来像真的 */
        app_batt_set((uint16_t)raw);
    }

    app_lora_set_rssi((int16_t)s_rssi, (int16_t)s_snr);

    /* ---------------- 每 2 秒"收到"一条消息 ---------------- */
    if ((s_tick % 40U) == 0U) {
        app_lora_set_message(FAKE_MSGS[s_msg_idx]);
        s_msg_idx = (s_msg_idx + 1U) % FAKE_MSG_COUNT;
    }
}

/* ---------------------------------------------------------------- */

void app_data_sim_start(void)
{
    s_tick       = 0;
    s_msg_idx    = 0;
    s_rssi       = -72;
    s_snr        = 78;
    s_last_phase = 0xFFFFFFFFU;

    /* 先填一组初始值，免得界面第一帧全是 0 */
    app_lora_set_state(APP_LORA_IDLE);
    app_lora_set_rssi((int16_t)s_rssi, (int16_t)s_snr);
    app_lora_set_message("SIM READY");

    lv_timer_create(sim_tick_cb, SIM_TICK_MS, NULL);
}
