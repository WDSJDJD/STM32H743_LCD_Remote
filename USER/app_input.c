/**
  ******************************************************************************
  * @file    app_input.c
  * @brief   摇杆 + 按键 + 电池电压的**驱动层**实现
  *
  *  驱动层职责：把硬件读数变成"物理量"，不做任何业务决策、不碰 g_app。
  *  定时调用、滤波、写 g_app 都是任务层（app_rtos_task.c）的事。
  *
  *  对外只有 4 个函数，见 app_input.h：
  *      app_input_hw_init()       初始化 GPIO + ADC1
  *      app_input_read_raw()      读一轮五通道原始值
  *      app_input_normalize()     原始值 -> -100..+100
  *      app_input_buttons_read()  读消抖后的按键掩码
  *
  *  其余全是 static 私有实现，不被别的 .c 调用。
  ******************************************************************************
  */
#include "app_input.h"
#include "app_data.h"       /* APP_BTN_JOY1/2 —— 按键掩码的位定义属于共享契约层 */
#include "main.h"           /* HAL 类型 + Error_Handler() */

/* ============================ 私有状态 ============================ */

static ADC_HandleTypeDef s_hadc;

/* ★ 硬件扫描序列是 6 个 rank，但对外只发布 5 个通道。
 *
 *   第 5、6 个 rank 都是电池通道，**连转两次**：
 *       第 5 个 rank = 预充转换，结果丢弃
 *       第 6 个 rank = 有效值，交给调用方
 *
 *   为什么必须这样（实测数据）：
 *       ADC 内部只有一个采样电容，换通道时它上面带着上一个通道的电压。
 *       在"摇杆"页能看到 **第 4 位（PA6/摇杆2Y）一变，第 5 位（PA7/电池）
 *       就跟着变** —— 因为它们在扫描序列里正是前后相邻。
 *       电池分压节点是 280.6kΩ 高阻，电容靠它建立本来余量就不宽裕，
 *       被紧邻的前一个通道一带就偏。
 *
 *   连转两次就解决了：第一次把电容拉到接近电池电压（数值本身不准，
 *   丢掉），第二次从正确的起点开始建立，读数才可信。
 *
 *   ⚠️ 改这里的数组长度时，**必须同步改 hw_adc_init() 里那个配置循环的
 *      上界**（要用 ADC_SCAN_N，不是 APP_INPUT_ADC_N）—— 漏改的话
 *      多出来的 rank 从来没被配置过，会转出 0，电量直接归零。
 *      上一次就是这么踩的坑。 */
static const uint32_t s_adc_channel[] = {
    ADC_CHANNEL_17,     /* rank1 PA1 -> 摇杆1 轴1 */
    ADC_CHANNEL_14,     /* rank2 PA2 -> 摇杆1 轴2 */
    ADC_CHANNEL_18,     /* rank3 PA4 -> 摇杆2 轴1 */
    ADC_CHANNEL_3,      /* rank4 PA6 -> 摇杆2 轴2 */
    ADC_CHANNEL_7,      /* rank5 PA7 -> 电池：预充转换，丢弃 */
    ADC_CHANNEL_7,      /* rank6 PA7 -> 电池：有效值 */
};

static const uint32_t s_adc_rank[] = {
    ADC_REGULAR_RANK_1, ADC_REGULAR_RANK_2, ADC_REGULAR_RANK_3,
    ADC_REGULAR_RANK_4, ADC_REGULAR_RANK_5, ADC_REGULAR_RANK_6,
};

/* 硬件扫描长度**从数组长度自动算**，不写死数字。
   这样以后加/减通道只需要改上面那两个数组，
   所有循环（配置、启动、取结果）会自动跟着变 ——
   就是为了避免"加了 rank 但忘了改循环上界"这种错误。 */
#define ADC_SCAN_N   (sizeof(s_adc_channel) / sizeof(s_adc_channel[0]))

/* 编译期自检：两个数组长度必须一致，否则 rank 和通道会错位 */
_Static_assert(sizeof(s_adc_channel) == sizeof(s_adc_rank),
               "s_adc_channel 和 s_adc_rank 长度不一致");

/* ============================ GPIO（私有） ============================ */

static void hw_gpio_init(void)
{
    GPIO_InitTypeDef g = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* ---- 四路摇杆滑臂 + 一路电池分压：模拟输入。
       注意 Pull 必须是 NOPULL —— 模拟输入上加内部上下拉会改变分压，读数就不准了。 ---- */
    g.Pin   = GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_4 | GPIO_PIN_6 | GPIO_PIN_7;
    g.Mode  = GPIO_MODE_ANALOG;
    g.Pull  = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &g);

    /* ---- 两个摇杆按键 ----
       原理图上按下接 3.3V -> 内部下拉，按下读高。
       接法相反就把 app_input.h 里的 APP_INPUT_BTN_ACTIVE_HIGH 改成 0。 */
    g.Pin   = GPIO_PIN_3 | GPIO_PIN_5;
    g.Mode  = GPIO_MODE_INPUT;
#if APP_INPUT_BTN_ACTIVE_HIGH
    g.Pull  = GPIO_PULLDOWN;
#else
    g.Pull  = GPIO_PULLUP;
#endif
    HAL_GPIO_Init(GPIOA, &g);
}

/* ============================ ADC1（私有） ============================ */

static void hw_adc_init(void)
{
    ADC_ChannelConfTypeDef ch = {0};
    uint32_t i;

    /* ---- 时钟 ----
       ★ H7 复位后 ADCSEL 默认是 PLL2P，而本工程的 SystemClock_Config
         根本没开 PLL2 —— 不显式改的话 ADC 拿不到时钟，读出来永远是 0。
         这里改用 CLKP(= per_ck = HSI 64MHz)，再由 ADC 自己的异步预分频
         /4 得到 16MHz（H743 的 ADC 时钟上限是 50MHz，留足余量）。 */
    __HAL_RCC_ADC12_CLK_ENABLE();                   /* ADC1/ADC2 共用 AHB1 上的 ADC12 时钟 */
    __HAL_RCC_ADC_CONFIG(RCC_ADCCLKSOURCE_CLKP);    /* 选 per_ck = HSI 64MHz 做 adc_ker_ck */

    s_hadc.Instance = ADC1;

    s_hadc.Init.ClockPrescaler        = ADC_CLOCK_ASYNC_DIV4;
    s_hadc.Init.Resolution            = ADC_RESOLUTION_12B;
    s_hadc.Init.ScanConvMode          = ADC_SCAN_ENABLE;          /* 一次触发转换整个序列 */
    s_hadc.Init.EOCSelection          = ADC_EOC_SINGLE_CONV;      /* 每转完一个通道就置 EOC */
    s_hadc.Init.LowPowerAutoWait      = DISABLE;
    s_hadc.Init.ContinuousConvMode    = DISABLE;                  /* 每次 Start 转一轮 */
    s_hadc.Init.NbrOfConversion       = ADC_SCAN_N;               /* 6：电池占了 2 个 rank */
    s_hadc.Init.DiscontinuousConvMode = DISABLE;
    s_hadc.Init.NbrOfDiscConversion   = 0;
    s_hadc.Init.ExternalTrigConv      = ADC_SOFTWARE_START;       /* 软件触发，不需要 TIM */
    s_hadc.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIGCONVEDGE_NONE;
    s_hadc.Init.ConversionDataManagement = ADC_CONVERSIONDATA_DR; /* 结果留在 DR，我们轮询读 */
    s_hadc.Init.Overrun               = ADC_OVR_DATA_OVERWRITTEN;
    s_hadc.Init.LeftBitShift          = ADC_LEFTBITSHIFT_NONE;
    s_hadc.Init.OversamplingMode      = DISABLE;

    if (HAL_ADC_Init(&s_hadc) != HAL_OK) {
        Error_Handler();
    }

    /* ---- 校准 ----
       H7 的 ADC 上电后必须做一次偏移校准，否则误差能到几十个 count。
       这个函数内部会等校准完成，只能在没有转换进行时调用。 */
    if (HAL_ADCEx_Calibration_Start(&s_hadc, ADC_CALIB_OFFSET, ADC_SINGLE_ENDED) != HAL_OK) {
        Error_Handler();
    }

    /* ---- 各通道的转换顺序 ----
       ⚠️ 上界必须是 ADC_SCAN_N（= 数组长度），**不是** APP_INPUT_ADC_N。
          这两个数不一样（6 vs 5），写错了多出来的 rank 就从来没被配置过，
          转换结果是 0，电量直接归零。 */
    for (i = 0; i < ADC_SCAN_N; i++) {
        ch.Channel      = s_adc_channel[i];
        ch.Rank         = s_adc_rank[i];
        /* 采样时间统一用最长档（810.5 周期 @16MHz = 50.7us）：
           - 摇杆电位器 10kΩ，源阻抗不低；
           - 电池分压的戴维南等效阻抗高达 280.6kΩ，
             只有长采样时间才够把内部采样电容充满（余量约 4.5 倍）。 */
        ch.SamplingTime = ADC_SAMPLETIME_810CYCLES_5;
        ch.SingleDiff   = ADC_SINGLE_ENDED;
        ch.OffsetNumber = ADC_OFFSET_NONE;
        ch.Offset       = 0;

        if (HAL_ADC_ConfigChannel(&s_hadc, &ch) != HAL_OK) {
            Error_Handler();
        }
    }
}

/* ============================ 按键（私有） ============================ */

/** 按键消抖：每位独立计数，连续 APP_INPUT_DEBOUNCE 次一致才认账 */
static uint8_t button_debounce(uint8_t raw)
{
    static uint8_t cnt[2] = { 0, 0 };
    static uint8_t stable = 0;
    uint32_t i;

    for (i = 0; i < 2; i++) {
        uint8_t now = (uint8_t)((raw >> i) & 1U);
        uint8_t old = (uint8_t)((stable >> i) & 1U);

        if (now != old) {
            cnt[i]++;
            if (cnt[i] >= APP_INPUT_DEBOUNCE) {
                cnt[i] = 0;
                if (now != 0U) {
                    stable |=  (uint8_t)(1U << i);
                } else {
                    stable &= (uint8_t)~(1U << i);
                }
            }
        } else {
            cnt[i] = 0;
        }
    }

    return stable;
}

/** 读两个按键脚，按 APP_INPUT_BTN_ACTIVE_HIGH 决定极性，合成位掩码 */
static uint8_t button_read_raw(void)
{
    uint8_t m = 0;

#if APP_INPUT_BTN_ACTIVE_HIGH
    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_3) == GPIO_PIN_SET) { m |= APP_BTN_JOY1; }
    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_5) == GPIO_PIN_SET) { m |= APP_BTN_JOY2; }
#else
    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_3) == GPIO_PIN_RESET) { m |= APP_BTN_JOY1; }
    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_5) == GPIO_PIN_RESET) { m |= APP_BTN_JOY2; }
#endif

    return m;
}

/* ============================ 驱动层接口 ============================ */

void app_input_hw_init(void)
{
    hw_gpio_init();
    hw_adc_init();
}

/**
  * @brief  读一轮：4 路摇杆 + 1 路电池。
  *
  *  ── 电池为什么要连转两次 ──
  *
  *  ADC 内部只有**一个采样电容**，换通道时它上面还带着上一个通道的电压。
  *  实测（在"摇杆"页看底部那行）：
  *
  *      ADC  [1]   [2]   [3]   [4]   [5]
  *            PA1   PA2   PA4   PA6   PA7
  *           rank1 rank2 rank3 rank4 rank5
  *
  *      **第 4 位一变，第 5 位就跟着变** —— 它们在扫描序列里正是前后相邻。
  *
  *  电池分压节点（PA7）的戴维南等效阻抗是
  *       1MΩ ∥ 390kΩ = 280.6kΩ
  *  是全系统最高的（摇杆电位器只有 ≤2.5kΩ），电容靠这个高阻建立本来
  *  余量就不宽裕，被紧邻的前一个通道一带就偏。
  *
  *  症状很隐蔽：偏 1~3 个 count，摇杆那边纹丝不动（100 单位 / 1750 counts），
  *  但电量百分比在曲线中段是 **1% ≈ 1.3 counts**，于是摇杆一动电量就跳 1~3%。
  *
  *  ── 解法：电池在扫描序列里占两个连续的 rank ──
  *  第一次（rank5）的唯一作用是把采样电容拉到接近电池电压，结果丢掉；
  *  第二次（rank6）紧接着从正确的起点开始建立，读数才可信。
  *
  *  ⚠️ 注意"整轮扫两遍"是**没用**的：那样电池前面仍然是 PA6。
  *     必须是电池**连着转两次**才行。
  *
  *  ★ 更彻底的办法是在分压电阻下端（PA7 对地）并一个 100nF 电容，
  *    把 280.6kΩ 的源阻抗降下来。加上它以后这个双转换就可以去掉。
  */
bool app_input_read_raw(uint16_t *out)
{
    uint16_t v[ADC_SCAN_N];
    uint32_t i;
    bool ok = false;

    if (out == NULL) {
        return false;
    }

    if (HAL_ADC_Start(&s_hadc) != HAL_OK) {
        return false;
    }

    for (i = 0; i < ADC_SCAN_N; i++) {
        if (HAL_ADC_PollForConversion(&s_hadc, 2U) != HAL_OK) {
            break;                  /* 超时，读到的值是半截的，别用 */
        }
        v[i] = (uint16_t)HAL_ADC_GetValue(&s_hadc);
    }

    if (i == ADC_SCAN_N) {
        ok = true;
    }

    (void)HAL_ADC_Stop(&s_hadc);

    if (!ok) {
        return false;
    }

    /* ---- 6 个转换结果 -> 对外 5 个通道 ----
       v[0..3] = 摇杆            -> out[0..3]
       v[4]    = 电池的预充转换，**丢弃**
       v[5]    = 电池的有效值    -> out[4] */
    for (i = 0; i < 4U; i++) {
        out[i] = v[i];
    }
    out[4] = v[5];

    return true;
}

int16_t app_input_normalize(uint16_t raw)
{
    int32_t d   = (int32_t)raw - APP_INPUT_CENTER;   /* 有符号偏移 */
    int32_t mag;
    int32_t out;

    /* 死区：中位附近的小抖动直接当 0 */
    if (d > -APP_INPUT_DEADZONE && d < APP_INPUT_DEADZONE) {
        return 0;
    }

    mag = (d < 0) ? -d : d;
    mag -= APP_INPUT_DEADZONE;

    out = (mag * 100) / (APP_INPUT_SPAN - APP_INPUT_DEADZONE);
    if (out > 100) {
        out = 100;
    }

    return (int16_t)((d < 0) ? -out : out);
}

uint8_t app_input_buttons_read(void)
{
    return button_debounce(button_read_raw());
}
