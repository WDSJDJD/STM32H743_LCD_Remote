/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    main.c
  * @brief   STM32H743ZIT6 + ST7796S(480x320, FMC/8080) + GT1151 + LVGL v9.3
  *          + FreeRTOS (CMSIS-RTOS2)
  *
  *  ── 接线 ──
  *      PD7  -> FMC_NE1      屏 CS     （真正的硬件片选，每次读写自动脉冲）
  *      PF0  -> FMC_A0       屏 RS     -> LCD_RS_A_INDEX = 0，数据地址 0x60000002
  *      PD4  -> FMC_NOE      屏 RD
  *      PD5  -> FMC_NWE      屏 WR
  *      D0..D15 -> PD14 PD15 PD0 PD1 PD8 PD9 PD10 / PE7..PE15
  *      PB0  -> LCD_RST      PB1 -> CTP_RST      PB2 -> CTP_INT
  *      PA8  -> TIM1_CH1     背光 PWM
  *      PB6/PB7 -> I2C1_SCL/SDA  触摸
  *      PC7  -> LORA_BUSY    预留给 LLCC68
  *
  *  ── 代码分层 ──
  *      main.c      只做 HAL 初始化 + 启动 FreeRTOS 内核（本文件）
  *      app_lvgl.c  硬件初始化 + LvglTask，RTOS 相关的东西都在那
  *      ui.c        纯界面，PC 模拟器和板子共用同一份，零硬件依赖
  *
  *  ── FreeRTOS 相关的两个关键改动 ──
  *      1. HAL 时基从 SysTick 换成 TIM6
  *         FreeRTOS 独占 SysTick，不改的话 HAL_Delay() 会永久挂死，
  *         而 LCD_Init() 里全是 HAL_Delay() -> 开机黑屏。
  *         -> Core/Src/stm32h7xx_hal_timebase_tim.c
  *      2. SVC / PendSV / SysTick 三个中断交给 FreeRTOS
  *         -> Core/Src/stm32h7xx_it.c 里已经不再定义它们
  ******************************************************************************
  */
/* USER CODE END Header */

#include "main.h"
#include "i2c.h"
#include "tim.h"
#include "gpio.h"
#include "fmc.h"
#include "SystemClock_Config.h"

#include "cmsis_os2.h"
#include "app_lvgl.h"
#include "app_input.h"
#include "app_comms.h"
#include "app_rtos_task.h"

/* ========================================================================== */

int main(void)
{
    /* MPU 必须在 HAL_Init 之前配好：后面要开 D-Cache，
       得先让 0x60000000 那块（FMC）变成 Device 属性，否则写像素会被缓存吃掉 */
    MPU_Config();

    HAL_Init();          /* HAL + 1ms 时基（TIM6，见 stm32h7xx_hal_timebase_tim.c） */

    SCB_EnableICache();
    SCB_EnableDCache();

    SystemClock_Config();    /* HSI 64MHz -> PLL -> SYSCLK 480MHz / HCLK 240MHz */

    MX_GPIO_Init();
    MX_FMC_Init();
    MX_I2C1_Init();
    MX_TIM1_Init();

    /* ---------------- 第 1 步：初始化 FreeRTOS 内核 ----------------
       此时**还没开始调度**，仍然是单线程，可以用 HAL_Delay()。 */
    if (osKernelInitialize() != osOK) {
        Error_Handler();
    }

    /* ---------------- 第 2 步：硬件 + LVGL + 界面 ----------------
       全放在调度器启动之前做，单线程、时序确定。
       里面会做：LCD_Init / 背光 / GT_Init / lv_init /
                 注册显示和输入设备 / ui_init。 */
#if !APP_HEADLESS
    app_lvgl_boot();
#endif

    /* ---------------- 第 3 步：ADC + 按键的硬件初始化 ----------------
       app_input_* 是驱动层（不含 RTOS），只负责把硬件配好。
       ADC1 五路扫描：PA1/PA2/PA4/PA6 摇杆 + PA7 电池分压，
       外加两个按键脚（PA3/PA5）。采集任务在第 4 步创建。 */
    app_input_hw_init();

    /* ---------------- 第 4 步：LoRa 模块初始化 ----------------
       ★ 不在这里初始化！
       LLCC68 的初始化要配 SPI + GPIO + 复位 + 射频参数，中间有一堆
       HAL_Delay 和 BUSY 等待。如果放在这里（调度器启动之前），
       一旦模块没接好把这里卡住，后面的 app_lvgl_start() 就永远执行不到，
       现象就是"背光亮着但屏幕全黑"——因为 LvglTask 没建，一帧都没画。

       所以 LoRa 的初始化放到 CommsTask 里做（见 app_comms.c），
       界面先跑起来，LoRa 之后再慢慢初始化；失败也不影响显示。 */
    /* (void)app_comms_boot();   ← 已挪到 CommsTask 内 */

    /* ---------------- 第 5 步：创建任务 ----------------
       优先级：LvglTask(AboveNormal) > InputTask/CommsTask(Normal)，
       保证界面刷新永远优先。 */
#if !APP_HEADLESS
    app_lvgl_start();
#endif
    app_input_start();
    app_comms_start();

    /* ---------------- 第 6 步：开跑 ----------------
       正常情况下永不返回，之后一切都在任务里。 */
    if (osKernelStart() != osOK) {
        Error_Handler();
    }

    /* 只有内核启动失败才会走到这里 */
    while (1)
    {
    }
}
