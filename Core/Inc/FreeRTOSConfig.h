/**
  ******************************************************************************
  * @file    FreeRTOSConfig.h
  * @brief   FreeRTOS 内核配置 —— STM32H743ZIT6 / Cortex-M7 / ARM Compiler 6
  *
  *  参考：STM32Cube_FW_H7 里 NUCLEO-H743ZI 的 FreeRTOS_ThreadCreation 例程，
  *        针对本工程（480MHz SYSCLK / 240MHz HCLK / LVGL v9）做了调整。
  *
  *  ── 几个必须知道的点 ──
  *
  *  1. configCPU_CLOCK_HZ = SystemCoreClock
  *     H7 上 SysTick 由 HCLK 驱动。本工程 RCC_HCLK_DIV2，所以
  *     SystemCoreClock = 240MHz（不是 480MHz 的 SYSCLK）。
  *     HAL_RCC_ClockConfig() 会把 SystemCoreClock 更新成 HCLK，正好对。
  *
  *  2. HAL 的时基必须换成 TIM6
  *     FreeRTOS 独占 SysTick，HAL_IncTick() 不能再靠它。
  *     见 Core/Src/stm32h7xx_hal_timebase_tim.c。
  *
  *  3. 中断优先级
  *     configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5。
  *     凡是调用 xxxFromISR() 的中断，NVIC 优先级数值必须 >= 5，
  *     否则会命中 configASSERT 死循环。EXTI/SPI-DMA 都注意。
  *
  *  4. configTOTAL_HEAP_SIZE
  *     任务栈都从这里分配（heap_4）。当前只有一个 LvglTask(8KB) +
  *     定时器任务(1KB) + 空闲任务，64KB 很宽裕，留给后面的
  *     CommsTask / InputTask / AppTask 也够。
  ******************************************************************************
  */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* 让编译器（而不是汇编器）看到这些定义 */
#if defined(__ICCARM__) || defined(__CC_ARM) || defined(__ARMCC_VERSION) || defined(__GNUC__)
#include <stdint.h>
extern uint32_t SystemCoreClock;
#endif

#ifndef CMSIS_device_header
#define CMSIS_device_header "stm32h7xx.h"
#endif

/* ---------------- 调度器 ---------------- */
#define configUSE_PREEMPTION                     1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION  0     /* CM7 用通用实现，更稳 */
#define configUSE_TICKLESS_IDLE                  0     /* 本工程不需要低功耗 */
#define configCPU_CLOCK_HZ                       ( SystemCoreClock )   /* = 240MHz */
#define configTICK_RATE_HZ                       ((TickType_t)1000)    /* 1ms */
#define configMAX_PRIORITIES                     ( 56 )
#define configMINIMAL_STACK_SIZE                 ((uint16_t)128)
#define configMAX_TASK_NAME_LEN                  ( 16 )
#define configUSE_16_BIT_TICKS                   0
#define configIDLE_SHOULD_YIELD                  1
#define configUSE_TIME_SLICING                   1

/* ---------------- 内存 ---------------- */
#define configSUPPORT_STATIC_ALLOCATION          1
#define configSUPPORT_DYNAMIC_ALLOCATION         1
#define configTOTAL_HEAP_SIZE                    ((size_t)( 64 * 1024 ))
#define configAPPLICATION_ALLOCATED_HEAP         0
#define configUSE_MALLOC_FAILED_HOOK             0     /* 堆不够时直接进断言 */

/* ---------------- 同步原语（LVGL 要用）----------------
 * LVGL 的 lv_freertos.c 需要：
 *   互斥量、递归互斥量、计数信号量、任务通知                   */
#define configUSE_MUTEXES                        1
#define configUSE_RECURSIVE_MUTEXES              1
#define configUSE_COUNTING_SEMAPHORES            1
#define configUSE_TASK_NOTIFICATIONS             1
#define configQUEUE_REGISTRY_SIZE                8
#define configUSE_QUEUE_SETS                     1

/* ---------------- 软件定时器 ---------------- */
#define configUSE_TIMERS                         1
#define configTIMER_TASK_PRIORITY                ( 2 )
#define configTIMER_QUEUE_LENGTH                 16
#define configTIMER_TASK_STACK_DEPTH             256

/* ---------------- 钩子 ---------------- */
#define configUSE_IDLE_HOOK                      0
#define configUSE_TICK_HOOK                      0
#define configCHECK_FOR_STACK_OVERFLOW           2     /* 用满就报，调试期强烈建议开 */

/* ---------------- 运行时统计 / 调试 ---------------- */
#define configGENERATE_RUN_TIME_STATS            0
#define configUSE_TRACE_FACILITY                 1
#define configUSE_STATS_FORMATTING_FUNCTIONS     1

/* ---------------- CMSIS-RTOS V2 包装层 ---------------- */
#define configUSE_OS2_THREAD_SUSPEND_RESUME      1
#define configUSE_OS2_THREAD_ENUMERATE           1
#define configUSE_OS2_EVENTFLAGS_FROM_ISR        1
#define configUSE_OS2_THREAD_FLAGS               1
#define configUSE_OS2_TIMER                      1
#define configUSE_OS2_MUTEX                      1

/* CMSIS-RTOS V2 的 osThreadNew 会把栈大小从"字节"换算成字，
   这个宏告诉它用的是 heap_4 */
#define USE_FreeRTOS_HEAP_4

/* ---------------- Cortex-M 中断优先级 ---------------- */
#ifdef __NVIC_PRIO_BITS
  #define configPRIO_BITS        __NVIC_PRIO_BITS
#else
  #define configPRIO_BITS        4
#endif

#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY          15
/* 凡是调用 FreeRTOS 的 xxxFromISR() 的中断，优先级数值都要 >= 5 */
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY     5

#define configKERNEL_INTERRUPT_PRIORITY \
    ( configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS) )
#define configMAX_SYSCALL_INTERRUPT_PRIORITY \
    ( configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS) )

/* ---------------- 断言 ----------------
 * 命中就关中断死循环。挂上调试器看调用栈即可定位。
 * 常见触发原因：ISR 优先级设得太高还调了 FromISR 的 API。 */
#define configASSERT( x )                                   \
    if ( ( x ) == 0 ) {                                     \
        taskDISABLE_INTERRUPTS();                           \
        __asm volatile ( "bkpt 0" );                        \
        for ( ;; );                                         \
    }

/* ---------------- 可裁剪的 API ---------------- */
#define INCLUDE_vTaskPrioritySet                 1
#define INCLUDE_uxTaskPriorityGet                1
#define INCLUDE_vTaskDelete                      1
#define INCLUDE_vTaskCleanUpResources            1
#define INCLUDE_vTaskSuspend                     1
#define INCLUDE_vTaskDelayUntil                  1
#define INCLUDE_vTaskDelay                       1
#define INCLUDE_xTaskGetSchedulerState           1
#define INCLUDE_xTaskGetCurrentTaskHandle        1
#define INCLUDE_uxTaskGetStackHighWaterMark      1
#define INCLUDE_xTaskGetIdleTaskHandle           1
#define INCLUDE_eTaskGetState                    1
#define INCLUDE_xTimerPendFunctionCall           1
#define INCLUDE_xQueueGetMutexHolder             1
#define INCLUDE_xTaskAbortDelay                  1

/* ---------------- 中断向量接管 ----------------
 * port.c 通过这两个宏直接定义 SVC_Handler / PendSV_Handler，
 * 所以 Core/Src/stm32h7xx_it.c 里不能再定义它们（会重复符号）。
 *
 * SysTick_Handler 由 CMSIS_RTOS_V2/cmsis_os2.c 提供
 * （USE_CUSTOM_SYSTICK_HANDLER_IMPLEMENTATION == 0），
 * 同样不能自己在 it.c 里定义。 */
#define vPortSVCHandler           SVC_Handler
#define xPortPendSVHandler        PendSV_Handler
#define USE_CUSTOM_SYSTICK_HANDLER_IMPLEMENTATION   0

#endif /* FREERTOS_CONFIG_H */
