# STM32H743_LCD_Remote

STM32H743ZIT6 + 480×320 电容触摸屏 + LVGL 9.3 + FreeRTOS 的**手机式界面遥控器**，
通过 LLCC68 LoRa 模块无线控制自平衡小车。

| 主屏幕 | 下拉控制中心 |
|:---:|:---:|
| ![主屏幕](docs/preview.png) | ![控制中心](docs/preview-control.png) |

> 以上截图来自 `sim/` 里的 PC 模拟器 —— 它和固件跑的是**同一份 `ui_*.c`**，
> 只是把底层显示/输入换成了 SDL，所以界面和真机一致。

## 硬件

| 部件 | 型号 | 接口 |
|---|---|---|
| 主控 | STM32H743ZIT6 @ 480 MHz | — |
| LCD | 480×320 电容触摸屏（ST7796S） | FMC |
| 触摸 | GT1151 | I2C1 |
| 无线 | LLCC68 / A32C-S400A22S2a，433 MHz | SPI2 |
| 摇杆 | 双路模拟摇杆 | ADC |
| 电池检测 | 分压采样 | ADC |

## 软件架构

```
┌─────────────┐  ┌─────────────┐  ┌─────────────┐
│  LvglTask   │  │  InputTask  │  │  CommsTask  │
│  LVGL 刷新  │  │  ADC 采样   │  │  LoRa 收发  │
└──────┬──────┘  └──────┬──────┘  └──────┬──────┘
       │                │                │
       └────────────────┴────────────────┘
                        │
                 ┌──────┴──────┐
                 │   app_data  │  零依赖契约层
                 └──────┬──────┘
                        │
        ┌───────┬───────┴───────┬────────┐
        │       │               │        │
   app_comms  app_llcc68    ui_apps   ui_*
```

**分层原则**：
- `app_data` 零依赖 —— 任务、驱动、UI 的唯一交点
- `app_llcc68` 只依赖 HAL —— 严格按官方 `sx126x_driver.c` 移植
- `ui_*.c` 零 HAL/RTOS 依赖 —— 可在 PC 模拟器里跑

## 目录

```
USER/
  app_data.h/.c      零依赖契约层
  app_llcc68.h/.c    LLCC68 驱动
  app_comms.h/.c     通讯状态机（100 ms 周期）
  app_input.c        摇杆/触摸输入
  app_lvgl.c         LVGL 移植
  ui_apps.c          应用界面
  ui_*.c             各页面
Core/                CubeMX 生成的启动/时钟/中断
  stm32h7xx_hal_timebase_tim.c   自定义 HAL 时基（TIM6）
LVGL/lvgl/src        LVGL 9.3.0 内核
MIDDLEWARES/         FreeRTOS
sim/                 PC 模拟器源码（UI 预览和调试）
MDK-ARM/             Keil 工程（只提交 .uvprojx）
```

## LoRa 参数

```c
freq     = 433 MHz
sf       = 5           /* 空中时间约 16 ms */
bw       = 4           /* ★ 4 = 125 kHz（0 是 7.8 kHz，曾经踩过的坑）*/
cr       = 1           /* 4/5 */
preamble = 8
tx_dbm   = 22
```

## 编译

用 Keil MDK（AC6）打开 `MDK-ARM/STM32 with LCD.uvprojx`，F7 编译。

LVGL 的 `tests/demos/docs/examples/scripts/env_support` 为了控制仓库体积没有提交，
如果需要请从 [LVGL v9.3.0](https://github.com/lvgl/lvgl/tree/v9.3.0) 补齐。

## 相关仓库

- 被控端：https://github.com/WDSJDJD/STM32H743_BalanceRobot