/**
  ******************************************************************************
  * @file    app_lvgl.h
  * @brief   LVGL 集成层 —— 显示 / 触摸 / 界面的初始化
  *
  *  ── 分层 ──
  *      本文件 / app_lvgl.c  = 驱动层：把 LCD、触摸、LVGL、界面都装起来
  *      app_rtos_task.c      = 任务层：app_lvgl_start() / app_lvgl_task()
  *
  *      本文件**不含任何 RTOS 代码**（不 include cmsis_os2.h、不创建任务），
  *      只负责"把 LVGL 环境搭好"。任务怎么跑是任务层的事。
  *
  *  ── 完整启动顺序（见 Core/Src/main.c）──
  *      osKernelInitialize()
  *      app_lvgl_boot()       ← 本文件：LCD/背光/触摸/lv_init/注册设备/建界面
  *      app_input_hw_init()   ← 驱动层：ADC + 按键 GPIO
  *      app_lvgl_start()      ← 任务层：创建 LvglTask
  *      app_input_start()     ← 任务层：创建 InputTask
  *      osKernelStart()
  ******************************************************************************
  */
#ifndef __APP_LVGL_H__
#define __APP_LVGL_H__

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 *  TEST_LEVEL 分级调试开关（影响 app_lvgl_boot() 的行为）
 *
 *    1 = 只画三个色块     底层自检（屏 / FMC / 背光），**不启动 RTOS 调度器**
 *    2 = 触摸校准         把 GT1151 的原始坐标和映射后的坐标打在屏上
 *    0 = 正常跑 LVGL 界面  日常使用
 * ========================================================================== */
#define TEST_LEVEL      0
/* 无屏模式：屏坏了或者调试遥控时用。
   1 = 跳过 LCD_Init / LVGL / 触摸，只跑输入采集和 LoRa 通讯。
   好处：不再刷 FMC，芯片不额外发热；遥控功能完全正常。
   界面相关的调试信息看不到，但被控端串口能看 j1=/rx=。 */
#define APP_HEADLESS    1

/**
  * @brief  在 osKernelStart() **之前**调用。
  *         顺序：LCD 复位/初始化 -> 背光 -> 触摸探测 -> lv_init ->
  *               注册显示/输入设备 -> 建界面。
  *         全放在调度器之前做，是单线程的，时序完全确定；
  *         此时 HAL_Delay() 走 TIM6 时基，是正常的。
  *         TEST_LEVEL == 1 时本函数画完色块就地死循环，不会返回。
  */
void app_lvgl_boot(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_LVGL_H__ */
