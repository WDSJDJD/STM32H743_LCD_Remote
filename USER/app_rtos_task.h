/**
  ******************************************************************************
  * @file    app_rtos_task.h
  * @brief   **任务层**对外接口 —— 全工程所有 FreeRTOS 任务都在这里创建
  *
  *  ── 三层结构 ──
  *
  *      驱动层    app_lcd / app_input / app_lvgl ...   只碰硬件，不含 RTOS
  *      任务层    本文件 / app_rtos_task.c             创建任务、搬运数据
  *      契约层    app_data.h / app_data.c              共享数据，零依赖
  *
  *      依赖方向严格单向：任务层 -> 驱动层 -> 契约层。
  *      驱动层里不允许出现 cmsis_os2.h / FreeRTOS.h。
  *
  *  ── 任务清单 ──
  *
  *      任务        优先级                      职责
  *      ────────────────────────────────────────────────────────────────
  *      LvglTask    osPriorityAboveNormal       lv_timer_handler()，刷界面
  *      InputTask   osPriorityNormal            ADC+按键 -> g_app
  *      (CommsTask) (osPriorityAboveNormal)     阶段4：LLCC68 收发
  *      (AppTask)   (osPriorityLow)             阶段5：业务逻辑
  *
  *      界面永远优先 —— 摇杆数据晚几十毫秒没人感觉得到，
  *      界面卡一下立刻就看出来了。
  *
  *  ── 命名约定 ──
  *      每个任务一对：<子系统>_start() 负责创建，<子系统>_task() 是任务体。
  *      main.c 只调用 start()，从不直接碰任务体。
  ******************************************************************************
  */
#ifndef __APP_RTOS_TASK_H__
#define __APP_RTOS_TASK_H__

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 *  LvglTask
 * ========================================================================== */

/** 栈大小按**字节**算（CMSIS-RTOS2 的 osThreadAttr_t 就是字节，
 *  内部会除以 sizeof(StackType_t) 换算成字）。
 *  LVGL 渲染比较吃栈：控件树遍历 + 字体渲染都有递归。
 *  8KB 是够用的起点，跑起来之后用
 *      uxTaskGetStackHighWaterMark(osThreadGetId())
 *  看看还剩多少再微调。 */
#define APP_LVGL_TASK_NAME      "LvglTask"
#define APP_LVGL_TASK_STACK     8192U

/** lv_timer_handler() 返回的"下次唤醒时间"上限（ms）。
 *  没有它的话，没有定时器时返回值是 LV_NO_TIMER_READY(0xFFFFFFFF)，
 *  直接丢给 osDelay 会睡 49 天。 */
#define APP_LVGL_MAX_SLEEP_MS   20U

/**
  * @brief  创建 LvglTask。
  *         必须在 app_lvgl_boot() 之后（界面要先建好）、
  *         osKernelStart() **之前**调用。
  */
void app_lvgl_start(void);

/**
  * @brief  LvglTask 任务体，永不返回。可直接当 osThreadNew 的入口函数。
  */
void app_lvgl_task(void *argument);

/* ==========================================================================
 *  InputTask
 * ========================================================================== */

#define APP_INPUT_TASK_NAME     "InputTask"
#define APP_INPUT_TASK_STACK    2048U       /**< 栈大小，单位字节 */
#define APP_INPUT_PERIOD_MS     20U         /**< 采集周期，20ms = 50Hz */

/**
  * @brief  创建 InputTask。
  *         必须在 app_input_hw_init() 之后、osKernelStart() **之前**调用。
  */
void app_input_start(void);

/**
  * @brief  InputTask 任务体，永不返回。可直接当 osThreadNew 的入口函数。
  */
void app_input_task(void *argument);

#ifdef __cplusplus
}
#endif

#endif /* __APP_RTOS_TASK_H__ */
