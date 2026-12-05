/**
  ******************************************************************************
  * @file    stm32h7xx_hal_timebase_tim.c
  * @brief   HAL 时基改用 TIM6 —— 因为 FreeRTOS 独占了 SysTick
  *
  *  ── 为什么必须有这个文件 ──
  *
  *  HAL 默认用 SysTick 产生 1ms 时基（HAL_InitTick -> SysTick_Handler ->
  *  HAL_IncTick）。而 FreeRTOS 在 Cortex-M 上**必须**独占 SysTick 做任务调度。
  *
  *  于是 HAL_Delay() 会永远等不到 uwTick 增长 —— **直接死锁**。
  *  而 USER/lcd.c 的 LCD_Init() 里全是 HAL_Delay()（复位 20ms、
  *  SWRESET 120ms、SLPOUT 120ms…），一旦死锁就是开机黑屏。
  *
  *  这个文件把 HAL 的时基换成 TIM6：
  *    + 每 1ms 触发一次 TIM6 更新中断
  *    + 中断里调 HAL_IncTick()
  *  HAL_InitTick / HAL_SuspendTick / HAL_ResumeTick 在 HAL 里是 __weak 的，
  *  这里提供强符号覆盖，不需要改 HAL 源码。
  *
  *  本文件来自 STM32Cube_FW_H7 的官方示例，仅补充注释。
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2017 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "stm32h7xx_hal.h"

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
static TIM_HandleTypeDef        TimHandle;
/* Private function prototypes -----------------------------------------------*/
void TIM6_DAC_IRQHandler(void);
/* Private functions ---------------------------------------------------------*/

/**
  * @brief  把 TIM6 配成 1ms 时基（覆盖 HAL 里的 __weak 版本）。
  * @note   由 HAL_Init() 调用一次，之后 HAL_RCC_ClockConfig() 每次改时钟
  *         都会再调一次（因为分频值要跟着重算）。所以这里的实现每次都会
  *         重新算 Prescaler，这是刻意的。
  * @param  TickPriority 时基中断优先级。
  */
HAL_StatusTypeDef HAL_InitTick (uint32_t TickPriority)
{
  RCC_ClkInitTypeDef    clkconfig;
  uint32_t              uwTimclock, uwAPB1Prescaler;
  uint32_t              uwPrescalerValue;
  uint32_t              pFLatency;

  /* TIM6 中断优先级。
     注意：本中断里只调 HAL_IncTick()，不碰任何 FreeRTOS API，
     所以优先级高低都不违反 FreeRTOS 的规则。 */
  if (TickPriority < (1UL << __NVIC_PRIO_BITS))
  {
    HAL_NVIC_SetPriority(TIM6_DAC_IRQn, TickPriority, 0U);
    HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
    uwTickPrio = TickPriority;
  }
  else
  {
    return HAL_ERROR;
  }

  __HAL_RCC_TIM6_CLK_ENABLE();

  HAL_RCC_GetClockConfig(&clkconfig, &pFLatency);
  uwAPB1Prescaler = clkconfig.APB1CLKDivider;

  /* APB1 分频不为 1 时，定时器时钟是 PCLK1 的两倍 */
  if (uwAPB1Prescaler == RCC_HCLK_DIV1)
  {
    uwTimclock = HAL_RCC_GetPCLK1Freq();
  }
  else
  {
    uwTimclock = 2UL * HAL_RCC_GetPCLK1Freq();
  }

  /* 先分到 1MHz 计数频率 */
  uwPrescalerValue = (uint32_t) ((uwTimclock / 1000000U) - 1U);

  TimHandle.Instance = TIM6;

  /* 1MHz / 1000 = 1kHz -> 每 1ms 一次更新中断 */
  TimHandle.Init.Period            = (1000000U / 1000U) - 1U;
  TimHandle.Init.Prescaler         = uwPrescalerValue;
  TimHandle.Init.ClockDivision     = 0;
  TimHandle.Init.CounterMode       = TIM_COUNTERMODE_UP;
  TimHandle.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

  if (HAL_TIM_Base_Init(&TimHandle) == HAL_OK)
  {
    return HAL_TIM_Base_Start_IT(&TimHandle);
  }

  return HAL_ERROR;
}

/**
  * @brief  暂停时基自增（关掉 TIM6 更新中断）。
  */
void HAL_SuspendTick(void)
{
  __HAL_TIM_DISABLE_IT(&TimHandle, TIM_IT_UPDATE);
}

/**
  * @brief  恢复时基自增。
  */
void HAL_ResumeTick(void)
{
  __HAL_TIM_ENABLE_IT(&TimHandle, TIM_IT_UPDATE);
}

/**
  * @brief  TIM6 更新中断的回调，每 1ms 一次。
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  UNUSED(htim);

  HAL_IncTick();
}

/**
  * @brief  TIM6 中断入口。
  */
void TIM6_DAC_IRQHandler(void)
{
  HAL_TIM_IRQHandler(&TimHandle);
}
