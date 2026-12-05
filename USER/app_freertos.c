/**
  ******************************************************************************
  * @file    app_freertos.c
  * @brief   FreeRTOS 要求应用层必须提供的回调
  *
  *  这些函数**不是可选的** —— FreeRTOSConfig.h 里开了对应开关之后，
  *  内核会直接调用它们，不实现就是未定义符号、链接失败。
  *
  *  本工程触发的原因：
  *    configSUPPORT_STATIC_ALLOCATION = 1
  *        -> 空闲任务(Idle)和定时器任务(Timer)由内核用**静态**内存创建，
  *           内存从哪来必须由应用通过下面两个回调告诉内核
  *    configCHECK_FOR_STACK_OVERFLOW = 2
  *        -> 检测到任务栈溢出时调用 vApplicationStackOverflowHook()
  *
  *  以后加新任务（CommsTask / InputTask / AppTask）也建议放在这个文件里，
  *  让"任务创建"集中在一处。
  ******************************************************************************
  */

#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
#include "cmsis_os2.h"

#include "main.h"

/* ==========================================================================
 *  空闲任务 / 定时器任务的静态内存
 * ========================================================================== */

static StaticTask_t xIdleTaskTCB;
static StackType_t  xIdleTaskStack[configMINIMAL_STACK_SIZE];

#if (configUSE_TIMERS == 1)
static StaticTask_t xTimerTaskTCB;
static StackType_t  xTimerTaskStack[configTIMER_TASK_STACK_DEPTH];
#endif

void vApplicationGetIdleTaskMemory(StaticTask_t **ppxIdleTaskTCBBuffer,
                                   StackType_t  **ppxIdleTaskStackBuffer,
                                   uint32_t      *pulIdleTaskStackSize)
{
    *ppxIdleTaskTCBBuffer   = &xIdleTaskTCB;
    *ppxIdleTaskStackBuffer = xIdleTaskStack;
    *pulIdleTaskStackSize   = configMINIMAL_STACK_SIZE;
}

#if (configUSE_TIMERS == 1)
void vApplicationGetTimerTaskMemory(StaticTask_t **ppxTimerTaskTCBBuffer,
                                    StackType_t  **ppxTimerTaskStackBuffer,
                                    uint32_t      *pulTimerTaskStackSize)
{
    *ppxTimerTaskTCBBuffer   = &xTimerTaskTCB;
    *ppxTimerTaskStackBuffer = xTimerTaskStack;
    *pulTimerTaskStackSize   = configTIMER_TASK_STACK_DEPTH;
}
#endif

/* ==========================================================================
 *  栈溢出钩子
 *
 *  命中说明某个任务的栈开小了。挂上调试器看 xTask / pcTaskName
 *  就知道是哪个任务，然后调大它的 stack_size。
 * ========================================================================== */

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    volatile TaskHandle_t t = xTask;
    volatile char        *n = pcTaskName;

    (void)t;
    (void)n;

    taskDISABLE_INTERRUPTS();
    for (;;)
    {
    }
}

/* ==========================================================================
 *  CMSIS-RTOS2 补丁：osThreadDetach()
 *
 *  LVGL 的 lv_cmsis_rtos2.c（lv_thread_delete）会调用 osThreadDetach()，
 *  但 ST 的 CMSIS_RTOS_V2/cmsis_os2.c **只声明没实现**它，链接会报：
 *      L6218E: Undefined symbol osThreadDetach (referred from lv_cmsis_rtos2.o)
 *
 *  语义上这里确实什么都不用做：
 *    - osThreadNew() 建出来的任务默认就是 detached 模式
 *      （attr_bits 不设 osThreadJoinable）；
 *    - FreeRTOS 里任务结束时自己 vTaskDelete(NULL) 就会释放 TCB 和栈，
 *      本来也没有"分离"这个动作，也没有 osThreadJoin 可配。
 *  所以补一个返回 osOK 的空实现即可。
 *
 *  ST 同样没实现 osThreadJoin()，但 LVGL 不用它，暂时不需要补。
 * ========================================================================== */

osStatus_t osThreadDetach(osThreadId_t thread_id)
{
    (void)thread_id;
    return osOK;
}
