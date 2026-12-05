/**
  ******************************************************************************
  * @file    app_input.h
  * @brief   摇杆 + 按键 + 电池电压的**驱动层**接口（ADC1 五通道 + 两个按键）
  *
  *  ── 分层 ──
  *      本文件 / app_input.c   = 驱动层：只管"读出原始值"和"换算成物理量"
  *      app_rtos_task.c        = 任务层：定时调用驱动层，把结果写进 g_app
  *
  *      驱动层**不包含任何 RTOS 头文件、不创建任务**，所以它也能被
  *      别的上下文（比如以后的低功耗唤醒、或者单元测试）直接调用。
  *
  *  ── 硬件 ──
  *      U4 摇杆：PA1(轴1滑臂) PA2(轴2滑臂) PA3(按下)
  *      U5 摇杆：PA4(轴1滑臂) PA6(轴2滑臂) PA5(按下)
  *      电池分压：PA7（上端 1MΩ / 下端 390kΩ，详见 app_data.h 的说明）
  *
  *      ADC1 的通道：PA1=INP17  PA2=INP14  PA4=INP18  PA6=INP3  PA7=INP7
  *      五路都在 ADC1 上（PA1 只在 ADC1 有，所以必须用 ADC1）。
  *
  *  ── 采集方式：轮询，不用 DMA ──
  *      每 20ms 读一次，一次 5 个通道，耗时约 260us，CPU 占用约 1.3%。
  *      不用 DMA 的好处是**没有 Cache 一致性问题** —— 否则 DMA 写的缓冲区
  *      在 D-Cache 打开的情况下必须做 invalidate 或者把内存配成 non-cacheable，
  *      为了几百微秒的采集不值得。
  ******************************************************************************
  */
#ifndef __APP_INPUT_H__
#define __APP_INPUT_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================ 标定参数 ============================
 * 摇杆是 10kΩ 电位器接 3.3V/GND，ADC 12 位（0..4095），中位约 2048。
 * 实测方法：把摇杆推到极限，看界面"摇杆"页底部 ADC 行的读数。
 */

/** **对外发布**的通道数：4 路摇杆 + 1 路电池。
 *
 *  ★ 这**不是** ADC 硬件扫描序列的长度。硬件上是 6 个 rank ——
 *    电池占了连续两个（第一个是抗串扰的预充转换，结果丢弃）。
 *    这个区别对调用方完全透明，你只管读 5 个通道。
 *    详细原因见 app_input.c 里 app_input_read_raw() 上面的注释。 */
#define APP_INPUT_ADC_N         5

/** 中位对应的 ADC 值 */
#define APP_INPUT_CENTER        2048

/** 死区（ADC 计数）。中位附近 ±这个范围都当成 0，
 *  避免摇杆自己漂 / 手一碰就跳。 */
#define APP_INPUT_DEADZONE      80

/** 中位到"算满量程"的距离（ADC 计数）。
 *  取 1750 而不是 2047，是因为电位器两头到不了轨（有几十欧的残余），
 *  留点余量才能推到 ±100。 */
#define APP_INPUT_SPAN          1750

/** 一阶低通滤波系数：新值权重 = 1/N。
 *  N=4 时约 60ms 的响应，手感顺滑又不迟钝。
 *  注意任务层是**五路一起**用这个系数滤波的（含电池），
 *  电池那一级额外的慢速滤波在 app_data.c 里（APP_BATT_FILTER_N）。 */
#define APP_INPUT_FILTER_N      4

/** 按键消抖：连续多少次读数一致才认账（20ms x 3 = 60ms） */
#define APP_INPUT_DEBOUNCE      3

/* ============================ 接线极性 ============================
 * 原理图上两个按键是"按下接 3.3V"，所以内部下拉、按下读高。
 * 如果你的板子是按下接 GND，把这里改成 0（会自动切成内部上拉 + 按下读低）。
 */
#define APP_INPUT_BTN_ACTIVE_HIGH   1

/* ============================ 轴的方向 ============================
 * 摇杆的 X/Y 哪一路是哪一路、方向正负，取决于机械安装方向和电位器接法。
 *
 * ★ 下面两组宏都能改方向，改动效果会叠加，**别同时用**：
 *     ROT90  做的是坐标旋转（90°）
 *     SIGN   做的是单轴取反（镜像）
 *   调方向的时候一次只动一个，动完立刻在界面上看效果。
 */

/** 摇杆坐标系旋转 90°：X' = Y, Y' = -X。
 *  摇杆在板上横着装（转 90°）时打开它。
 *  = 0 时不做任何旋转。 */
#define APP_JOY1_ROT90          1
#define APP_JOY2_ROT90          1

/** 单轴方向：+1 = ADC 变大对应数值变大，-1 = 反过来。
 *  注意这是**旋转之后**再乘的符号。 */
#define APP_JOY1_SIGN_X         (+1)
#define APP_JOY1_SIGN_Y         (+1)
#define APP_JOY2_SIGN_X         (+1)
#define APP_JOY2_SIGN_Y         (+1)

/* ============================ 驱动层接口 ============================ */

/**
  * @brief  初始化 GPIO 和 ADC1。
  *         必须在 FreeRTOS 调度器启动**之前**调用（内部会走 HAL 初始化，
  *         初始化失败会进 Error_Handler()）。
  */
void app_input_hw_init(void);

/**
  * @brief  读一轮 ADC：通道 0..3 是摇杆原始值，通道 4 是电池分压。
  * @param  out  长度必须是 APP_INPUT_ADC_N 的数组
  * @retval true = 五个通道全部读成功
  *         false = 中途超时（调用方**不要**用 out 里的值）
  * @note   内部用轮询，阻塞时间约 260us。只能在任务上下文调用。
  */
bool app_input_read_raw(uint16_t *out);

/**
  * @brief  原始 ADC 值 -> -100..+100（含死区处理）。
  * @note   纯函数，没有内部状态。
  */
int16_t app_input_normalize(uint16_t raw);

/**
  * @brief  读两个摇杆按键，返回**已经消抖**的位掩码（APP_BTN_xxx）。
  * @note   函数内部保存消抖状态，所以要按固定周期调用才有意义
  *         （任务层是 20ms 一次）。
  */
uint8_t app_input_buttons_read(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_INPUT_H__ */
