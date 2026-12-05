/**
 ******************************************************************************
 * @file    lcd.c
 * @brief   ST7796S 480x320 TFT, 16-bit 8080 parallel bus on STM32H743 FMC.
 *
 *  初始化序列与 TFT_eSPI 的 ST7796_Init.h 完全一致（去掉 SPI 事务包装）。
 *  目标屏幕：3.5" 480x320 IPS, ST7796S, 16 位 8080 并口。
 ******************************************************************************
 */
#include "lcd.h"

#if LCD_USE_PWM_BACKLIGHT
#include "tim.h"        /* 背光走 TIM1_CH1（PA8），PWM 20kHz */
#endif

/* ======================= 可调参数 ======================= */

/**
 * MADCTL (0x36)
 *   MY=0x80  MX=0x40  MV=0x20  ML=0x10  BGR=0x08  MH=0x04
 *
 * ST7796S 原生是 320(RGB) x 480(GATE) 竖屏，
 * 要显示成 480x320 横屏，**MV 位必须置 1**（行列交换）。
 *
 *   0x28 = MV + BGR          <- 先试这个
 *   0xE8 = MY|MX|MV|BGR      <- 上下/左右都反了就用这个
 *   0x68 = MV + MX + BGR
 *   0xA8 = MV + MY + BGR
 *
 * 现象 -> 改法：
 *   上下颠倒  : XOR 0x80 (MY)
 *   左右镜像  : XOR 0x40 (MX)
 *   红蓝颠倒  : XOR 0x08 (BGR)
 */
#define LCD_MADCTL      0x28

/**
 * 是否发送 INVON (0x21)。
 * 多数 3.5" ST7796S IPS 模组需要；若显示成“负片”（颜色整体反相），
 * 把下面改成 0，或者把 0x21 换成 0x20。
 */
#define LCD_USE_INVON   1

/* ======================= 内部函数 ======================= */

static void LCD_HW_Reset(void)
{
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(20);
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_SET);
    HAL_Delay(120);
}

static void LCD_WriteTable(const uint8_t *tab, uint16_t len)
{
    for (uint16_t i = 0; i < len; i++) {
        LCD_WriteData(tab[i]);
    }
}

/**
 * @brief ST7796S 初始化序列
 *        寄存器顺序核对自 TFT_eSPI TFT_Drivers/ST7796_Init.h
 */
static void ST7796S_Init(void)
{
    HAL_Delay(120);

    LCD_WriteCmd(0x01);                     /* SWRESET 软复位 */
    HAL_Delay(120);

    LCD_WriteCmd(0x11);                     /* SLPOUT 退出睡眠 */
    HAL_Delay(120);

    /* --- 使能扩展命令集 --- */
    LCD_WriteCmd(0xF0); LCD_WriteData(0xC3);
    LCD_WriteCmd(0xF0); LCD_WriteData(0x96);

    LCD_WriteCmd(0x36); LCD_WriteData(LCD_MADCTL);   /* 显示方向 */
    LCD_WriteCmd(0x3A); LCD_WriteData(0x55);         /* COLMOD: 16bit RGB565 */

    LCD_WriteCmd(0xB4); LCD_WriteData(0x01);         /* 列反转: 1-dot */

    LCD_WriteCmd(0xB6);                     /* Display Function Control */
    LCD_WriteData(0x80);
    LCD_WriteData(0x02);
    LCD_WriteData(0x3B);

    LCD_WriteCmd(0xE8);                     /* Display Output Ctrl Adjust */
    LCD_WriteData(0x40);
    LCD_WriteData(0x8A);
    LCD_WriteData(0x00);
    LCD_WriteData(0x00);
    LCD_WriteData(0x29);
    LCD_WriteData(0x19);
    LCD_WriteData(0xA5);
    LCD_WriteData(0x33);

    LCD_WriteCmd(0xC1); LCD_WriteData(0x06);         /* Power Control 2 */
    LCD_WriteCmd(0xC2); LCD_WriteData(0xA7);         /* Power Control 3 */
    LCD_WriteCmd(0xC5); LCD_WriteData(0x18);         /* VCOM Control */

    HAL_Delay(120);

    /* --- Gamma 正 --- */
    {
        static const uint8_t gamma_p[14] = {
            0xF0, 0x09, 0x0B, 0x06, 0x04, 0x15, 0x2F, 0x54,
            0x42, 0x3C, 0x17, 0x14, 0x18, 0x1B
        };
        LCD_WriteCmd(0xE0);
        LCD_WriteTable(gamma_p, sizeof(gamma_p));
    }

    /* --- Gamma 负 --- */
    {
        static const uint8_t gamma_n[14] = {
            0xE0, 0x09, 0x0B, 0x06, 0x04, 0x03, 0x2B, 0x43,
            0x42, 0x3B, 0x16, 0x14, 0x17, 0x1B
        };
        LCD_WriteCmd(0xE1);
        LCD_WriteTable(gamma_n, sizeof(gamma_n));
    }

    HAL_Delay(120);

    /* --- 关闭扩展命令集 --- */
    LCD_WriteCmd(0xF0); LCD_WriteData(0x3C);
    LCD_WriteCmd(0xF0); LCD_WriteData(0x69);

    HAL_Delay(120);

#if LCD_USE_INVON
    LCD_WriteCmd(0x21);                     /* INVON，IPS 屏一般需要 */
#endif

    LCD_WriteCmd(0x29);                     /* DISPON 开显示 */
    HAL_Delay(50);
}

/* ======================= 对外接口 ======================= */

void LCD_Init(void)
{
    LCD_HW_Reset();
    ST7796S_Init();

#if LCD_USE_MDMA
    LCD_MDMA_Init();
#endif

    LCD_Fill(0, 0, LCD_WIDTH - 1, LCD_HEIGHT - 1, 0x0000);
}

void LCD_SetWindow(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    /* 参数保护：LVGL 有时会传入越界区域 */
    if (x1 >= LCD_WIDTH)  x1 = LCD_WIDTH  - 1;
    if (y1 >= LCD_HEIGHT) y1 = LCD_HEIGHT - 1;
    if (x2 >= LCD_WIDTH)  x2 = LCD_WIDTH  - 1;
    if (y2 >= LCD_HEIGHT) y2 = LCD_HEIGHT - 1;

    LCD_WriteCmd(0x2A);                     /* CASET 列地址 */
    LCD_WriteData(x1 >> 8); LCD_WriteData(x1 & 0xFF);
    LCD_WriteData(x2 >> 8); LCD_WriteData(x2 & 0xFF);

    LCD_WriteCmd(0x2B);                     /* RASET 行地址 */
    LCD_WriteData(y1 >> 8); LCD_WriteData(y1 & 0xFF);
    LCD_WriteData(y2 >> 8); LCD_WriteData(y2 & 0xFF);

    LCD_WriteCmd(0x2C);                     /* RAMWR，之后写入自动递增 */
}

void LCD_DrawPixel(uint16_t x, uint16_t y, uint16_t color)
{
    LCD_SetWindow(x, y, x, y);
    LCD_DAT = color;
}

void LCD_Fill(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color)
{
    uint32_t n;

    if (x1 > x2) { uint16_t t = x1; x1 = x2; x2 = t; }
    if (y1 > y2) { uint16_t t = y1; y1 = y2; y2 = t; }

    n = (uint32_t)(x2 - x1 + 1) * (uint32_t)(y2 - y1 + 1);
    LCD_SetWindow(x1, y1, x2, y2);

    while (n--) {
        LCD_DAT = color;
    }
}

void LCD_Blit(const uint16_t *buf, uint32_t px_count)
{
    while (px_count--) {
        LCD_DAT = *buf++;
    }
}

/**
 * @brief 读 ID（RDDID 0x04），ST7796S 应返回 0x007796
 * @note  8080 读操作需要 FMC 的 BusTurnAroundDuration >= 1，
 *        且不少模组的 RD 走线较差，读不到很正常。读不到不影响显示。
 */
uint32_t LCD_ReadID(void)
{
    uint32_t id;

    LCD_WriteCmd(0x04);
    (void)LCD_ReadData();                   /* dummy */
    id  = (uint32_t)LCD_ReadData() << 16;
    id |= (uint32_t)LCD_ReadData() << 8;
    id |= (uint32_t)LCD_ReadData();

    return id;
}

void LCD_Backlight(uint8_t percent)
{
    if (percent > 100) percent = 100;

#if LCD_USE_PWM_BACKLIGHT
    /* PA8 = TIM1_CH1（本工程 Prescaler=0, Period=65535 -> 约 3.66kHz）
       percent 0~100 线性映射到占空比。

       注意 1：CCR 是 16 位寄存器，percent=100 时算出来是 Period+1 = 65536，
               会被截断成 0 -> 背光全灭！所以必须夹住。
       注意 2：本函数会被界面的"亮度"滑条反复调用，PWM 只需要启动一次，
               重复调 HAL_TIM_PWM_Start 会返回 HAL_ERROR（无害但不干净）。 */
    static uint8_t pwm_started = 0;

    uint32_t ccr = (uint32_t)((htim1.Init.Period + 1) * percent / 100U);
    if (ccr > htim1.Init.Period) {
        ccr = htim1.Init.Period;
    }
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, ccr);

    if (!pwm_started) {
        HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
        pwm_started = 1;
    }
#else
    /* PA8 不接 TIM1 时，把它配成 GPIO_Output 并在 CubeMX 里设 User Label 为 BL_CTR */
    HAL_GPIO_WritePin(BL_CTR_GPIO_Port, BL_CTR_Pin,
                      percent ? GPIO_PIN_SET : GPIO_PIN_RESET);
#endif
}

/* =====================================================================
 *                        可选：MDMA 异步刷屏
 *  H7 上 MDMA 做 内存 -> FMC 的块搬运最合适。
 *  缓冲区必须放在 AXI SRAM(RAM_D1, 0x24000000) 且被 MPU 配置为
 *  Non-cacheable，否则要自己 SCB_CleanDCache_by_Addr()。
 * ===================================================================== */
#if LCD_USE_MDMA

MDMA_HandleTypeDef hmdma_lcd;

static volatile uint8_t  blit_busy = 0;
static void (*flush_done_cb)(void) = NULL;

void LCD_SetFlushDoneCallback(void (*cb)(void))
{
    flush_done_cb = cb;
}

void LCD_MDMA_Init(void)
{
    __HAL_RCC_MDMA_CLK_ENABLE();

    hmdma_lcd.Instance = MDMA_Channel0;
    hmdma_lcd.Init.Request              = MDMA_REQUEST_SW;
    hmdma_lcd.Init.TransferTriggerMode  = MDMA_BLOCK_TRANSFER;
    hmdma_lcd.Init.Priority             = MDMA_PRIORITY_HIGH;
    hmdma_lcd.Init.Endianness           = MDMA_LITTLE_ENDIANNESS_PRESERVE;
    hmdma_lcd.Init.SourceInc            = MDMA_SRC_INC_HALFWORD;
    hmdma_lcd.Init.DestinationInc       = MDMA_DEST_INC_DISABLE;
    hmdma_lcd.Init.SourceDataSize       = MDMA_SRC_DATASIZE_HALFWORD;
    hmdma_lcd.Init.DestDataSize         = MDMA_DEST_DATASIZE_HALFWORD;
    hmdma_lcd.Init.DataAlignment        = MDMA_DATAALIGN_PACKENABLE;
    hmdma_lcd.Init.BufferTransferLength = 128;
    hmdma_lcd.Init.SourceBurst          = MDMA_SOURCE_BURST_32BEATS;
    hmdma_lcd.Init.DestBurst            = MDMA_DEST_BURST_16BEATS;
    hmdma_lcd.Init.SourceBlockAddressOffset = 0;
    hmdma_lcd.Init.DestBlockAddressOffset   = 0;

    if (HAL_MDMA_Init(&hmdma_lcd) != HAL_OK) {
        Error_Handler();
    }

    HAL_NVIC_SetPriority(MDMA_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(MDMA_IRQn);
}

void LCD_BlitAsync(const uint16_t *buf, uint32_t px_count)
{
    blit_busy = 1;
    if (HAL_MDMA_Start_IT(&hmdma_lcd, (uint32_t)buf,
                          (uint32_t)&LCD_DAT, px_count * 2U, 1U) != HAL_OK) {
        blit_busy = 0;
    }
}

void LCD_WaitBlitDone(void)
{
    while (blit_busy) { }
}

/* 由 HAL 在传输完成中断里调用 */
void HAL_MDMA_XferCpltCallback(MDMA_HandleTypeDef *hmdma)
{
    if (hmdma->Instance == MDMA_Channel0) {
        blit_busy = 0;
        if (flush_done_cb) {
            flush_done_cb();
        }
    }
}

#endif /* LCD_USE_MDMA */
