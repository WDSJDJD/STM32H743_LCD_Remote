/**
  ******************************************************************************
  * @file    app_data_sim.h
  * @brief   PC 模拟器假数据源（只在 sim 工程里编译）
  ******************************************************************************
  */
#ifndef __APP_DATA_SIM_H__
#define __APP_DATA_SIM_H__

#ifdef __cplusplus
extern "C" {
#endif

/**
  * @brief  启动假数据源：起一个 50ms 的 lv_timer，往 g_app 里写
  *         摇杆 / 按钮 / LoRa 状态 / RSSI / 假消息。
  *
  *         必须在 ui_init() 之后调用 —— ui_init() 里会 app_data_init()
  *         把 g_app 清零，先起假数据源会被覆盖掉。
  */
void app_data_sim_start(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_DATA_SIM_H__ */
