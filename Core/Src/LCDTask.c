#include "LCDTask.h"
#include "LCD.h"
#include "event_groups.h"
#include "task.h"
#include <math.h>
#include <stdio.h>

/*
 * 阅读顺序
 * 1. Dmm.c 的 HAL_ADC_ConvCpltCallback 把最新的 DmmData 写进邮箱。
 * 2. vLCDNotifyDmmFromISR 比较前后两次的显示值，申请设置相应的事件位。
 * 3. vLCDTask 收到事件，读一次邮箱，再把对应的数值格式化为文字。
 * 4. LCD.c 的 LCD_DrawTextBox 把文字转换成像素，交给 sendPixels 发送。
 *
 * 邮箱保存“最新读数是多少”，事件组记录“哪个区域需要重画”。
 */

// 横屏坐标以左上角为原点。两个框的顶边都在第 208 行（从 0 开始）。
#define STATUS_Y      (LCD_HEIGHT - 32U)
#define STATUS_HEIGHT 16U
#define POWER_X       12U
#define POWER_WIDTH   88U
#define DMM_X         (POWER_X + POWER_WIDTH + 12U)
#define DMM_WIDTH     116U

// 任务创建事件组后，中断才能使用这个句柄。任务启动前它的值为 NULL。
static EventGroupHandle_t volatile lcdEventGroup;

// 下标与 Dmm.c 中 cGetDMMRange() 的返回值一致，限值单位为 V 或 Ω。
static const struct {
    const char *label;
    float limit;
} ranges[] = {
    {"50V", 50}, {"10V", 10}, {"2V", 2},
    {"1k", 1000}, {"10k", 10000}, {"100k", 100000}, {"1M", 1000000}
};

// UNIT_INVALID 表示没有有效档位，UNIT_OL 表示该档位下的读数无效或超量程。
typedef enum { UNIT_INVALID, UNIT_OL, UNIT_V, UNIT_R, UNIT_KR, UNIT_MR } ReadingUnit;
typedef struct {
    long rounded;  // 带符号的整数，例如 -1.234 V 对应 -1234
    int decimals;  // 小数位数，上例为 3
    ReadingUnit unit;  // 显示单位或异常状态，上例为 UNIT_V
} Reading;

/**
 * @brief 给出保留小数时需要的放大倍数，供四舍五入和拆分整数、小数部分使用。
 * @param[in] decimals 要保留的小数位数，调用处只传 1、2 或 3。
 * @return 对应的倍数 10、100 或 1000。例如保留两位小数时返回 100。
 */
static unsigned long decimalFactor(int decimals)
{
    return decimals == 3 ? 1000UL : (decimals == 2 ? 100UL : 10UL);
}

/**
 * @brief 把万用表原始读数转换成屏幕准备显示的数值，尚未生成字符串。
 * @param[in] data 邮箱中的一份数据。用 range 选择量程，result 的单位为 V 或 Ω。
 * @return Reading 结构体，包含取整后的数值、小数位数和单位。异常时看 unit。
 * @note 例如 10 kΩ 档测得 4700 Ω，返回 4700、3、UNIT_KR，最终显示 4.700kR。
 *       中断和任务共用此函数，确保二者按相同精度判断和显示。
 */
static Reading displayReading(DmmData data)
{
    if (data.range >= sizeof(ranges) / sizeof(ranges[0])) {
        return (Reading){.unit = UNIT_INVALID};
    }
    const bool voltage = data.range <= 2;
    const float magnitude = fabsf(data.result);
    // 非有限数、超量程、负电阻都显示 OL。电压允许为负数。
    if (!isfinite(data.result) || magnitude > ranges[data.range].limit ||
        (!voltage && data.result < 0)) {
        return (Reading){.unit = UNIT_OL};
    }
    // 电压直接用 V，电阻按大小换算成 Ω、kΩ 或 MΩ。
    ReadingUnit unit = UNIT_V;
    float value = magnitude;
    // 50 V 档保留两位小数，另外两个电压档保留三位。
    int decimals = data.range == 0 ? 2 : 3;
    if (!voltage) {
        if (magnitude >= 999950.0f) {
            value /= 1000000.0f;
            unit = UNIT_MR;
        } else if (magnitude >= 999.95f) {
            value /= 1000.0f;
            unit = UNIT_KR;
        } else {
            unit = UNIT_R;
        }
        decimals = value < 10 ? 3 : (value < 100 ? 2 : 1);
    }
    // 先对绝对值四舍五入，再恢复符号，避免显示 -0.000。
    const long rounded = (long)(value * decimalFactor(decimals) + 0.5f);
    return (Reading){data.result < 0 ? -rounded : rounded, decimals, unit};
}

/**
 * @brief 把电源电压四舍五入到 0.01 V，过滤屏幕精度以下的波动。
 * @param[in] volts 已还原分压比的实际电源电压，单位 V。
 * @return 以 0.01 V 为单位的整数。例如 10.342 V 返回 1034。
 *         非有限数或超出 0 至 99.99 V 显示范围时返回 -1。
 */
static long powerCentivolts(float volts)
{
    if (!isfinite(volts) || volts < 0.0f || volts > 99.99f) {
        return -1;
    }
    //放大100倍再四舍五入取整实现保留两位小数,10.327 -> 1032.7+0.5 = 1033.2 -> 1033 -> 10.33
    return (long)(volts * 100.0f + 0.5f);
}

/**
 * @brief 在 ADC 的 DMA 完成中断中判断哪些显示内容发生变化，并请求设置事件位。
 * @param[in] data 指向刚写入邮箱的 DmmData，包含档位、万用表读数和电源电压。
 * @param[in,out] woken 指向回调中的任务切换标志。回调最初将它设为 pdFALSE，
 *                     写邮箱和发送事件都可能将它设为 pdTRUE，表示应请求任务切换。
 * @return 无返回值。通知通过事件组传递，由 vLCDTask 负责绘制。
 * @note FromISR 表示从中断调用。这里不格式化字符串，也不等待 SPI 传输。
 */
void vLCDNotifyDmmFromISR(const DmmData *data, BaseType_t *woken)
{
    // static 让这些变量在函数返回后继续保存，供下次采样比较。
    //判断是否为第一次调用
    static bool first = true;
    //上一次信息
    static uint8_t lastRange;
    static Reading lastReading;
    static long lastPower;
    // 本地待发送的位，两个区域同时变化时为 0b11。
    static EventBits_t pending; 

    const Reading reading = displayReading(*data);
    const long power = powerCentivolts(data->vPwr);
    // |= 会保留已设置的其他位。即使数值相同，换档也要更新右侧档位文字。
    if (first || data->range != lastRange || reading.unit != lastReading.unit ||
        reading.decimals != lastReading.decimals || reading.rounded != lastReading.rounded) {
        pending |= LCD_EVENT_DMM;
    }
    if (first || power != lastPower) {
        pending |= LCD_EVENT_PWR;
    }
    first = false;
    lastRange = data->range;
    lastReading = reading;
    lastPower = power;

    if (pending == 0) {
        return;
    }
    // LCD 任务启动前只需保留邮箱中的值，启动后会主动重绘。
    if (lcdEventGroup == NULL) {
        pending = 0;
        return;
    }
    // pdPASS 表示请求已进入定时器任务队列。实际置位由定时器任务完成。
    // 队列满时保留 pending，下一次采样重试。清零 pending 只影响本地变量。
    if (xEventGroupSetBitsFromISR(lcdEventGroup, pending, woken) == pdPASS) {
        pending = 0;
    }
}

/**
 * @brief 拼出右侧万用表文字，例如 "DMM-10k:4.700kR"。R 表示 Ω。
 * @param[out] out 接收字符串的字符数组。无档位时写入 "DMM--:--"，超量程时显示 OL。
 * @param[in] capacity out 的总字节数，包含末尾的空字符。调用处传 sizeof(reading)。
 * @param[in] data 从邮箱取得的数据，使用 range 和 result。
 * @return 无返回值。生成的文字写入 out，随后由调用者交给 LCD_DrawTextBox。
 */
static void formatReading(char *out, size_t capacity, DmmData data)
{
    static const char *const units[] = {
        [UNIT_V] = "V", [UNIT_R] = "R", [UNIT_KR] = "kR", [UNIT_MR] = "MR"
    };
    const Reading reading = displayReading(data);
    if (reading.unit == UNIT_INVALID) {
        sniprintf(out, capacity, "DMM--:--");
        return;
    }
    const char *range = ranges[data.range].label;
    if (reading.unit == UNIT_OL) {
        sniprintf(out, capacity, "DMM-%s:OL", range);
        return;
    }
    const unsigned long factor = decimalFactor(reading.decimals);
    const unsigned long rounded = reading.rounded < 0 ? -reading.rounded : reading.rounded;
    const char *sign = reading.rounded < 0 ? "-" : "";
    // 例如 4007 / 1000 得到整数 4，4007 % 1000 得到余数 7。
    // %0*lu 中的 * 取 reading.decimals 指定的宽度，用 0 补齐，最终拼成 4.007。
    sniprintf(out, capacity, "DMM-%s:%s%lu.%0*lu%s", range, sign, rounded / factor,
              reading.decimals, rounded % factor, units[reading.unit]);
}

/**
 * @brief 拼出左侧电源文字，例如 "Pwr:10.34V"。无效电压显示 "Pwr:--V"。
 * @param[out] out 存放生成文字的字符数组。
 * @param[in] capacity out 的总字节数，包含末尾的空字符。调用处传 sizeof(power)。
 * @param[in] volts 邮箱中的 vPwr，单位 V，已经乘过分压系数 13。
 * @return 无返回值。结果写入 out，此函数不操作屏幕。
 */
static void formatPower(char *out, size_t capacity, float volts)
{
    const long rounded = powerCentivolts(volts);
    if (rounded < 0) {
        sniprintf(out, capacity, "Pwr:--V");
        return;
    }
    sniprintf(out, capacity, "Pwr:%ld.%02ldV", rounded / 100, rounded % 100);
}

/**
 * @brief LCD 任务入口。初始化屏幕，然后等待事件、读取邮箱、重绘对应区域。
 * @param[in] pvParameters 由 xTaskCreate 传给任务的参数。本项目传 NULL，未使用。
 * @return 无返回值。任务一直运行，没有刷新请求时阻塞在 xEventGroupWaitBits。
 * @note 外层循环处理初始化与故障重试。内层循环处理一次次正常刷新。
 */
void vLCDTask(void *pvParameters)
{
    (void)pvParameters;
    // 事件组与任务同寿命，屏幕重启时不重新分配。
    lcdEventGroup = xEventGroupCreate();
    configASSERT(lcdEventGroup != NULL);
    for (;;) {
        if (!LCD_Init()) {
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        // 首次启动和故障恢复时，屏幕已清空，强制重绘两个区域。
        xEventGroupSetBits(lcdEventGroup, LCD_EVENT_ALL);
        for (;;) {
            const EventBits_t bits = xEventGroupWaitBits(
                lcdEventGroup, LCD_EVENT_ALL, pdTRUE, pdFALSE, portMAX_DELAY);
            // 两位可以同时置位。共用一次邮箱快照，分别重绘。
            const DmmData data = xGetDmmData();
            // bit1 控制左侧电源框
            if (bits & LCD_EVENT_PWR) {
                char power[16];
                formatPower(power, sizeof(power), data.vPwr);
                if (!LCD_DrawTextBox(POWER_X, STATUS_Y, POWER_WIDTH, STATUS_HEIGHT,
                                     power, 1, LCD_NAVY, LCD_LIGHT_BLUE)) {
                    break;
                }
            }
            // bit0 控制右侧万用表框
            if (bits & LCD_EVENT_DMM) {
                char reading[24];
                formatReading(reading, sizeof(reading), data);
                if (!LCD_DrawTextBox(DMM_X, STATUS_Y, DMM_WIDTH, STATUS_HEIGHT,
                                     reading, 1, LCD_NAVY, LCD_LIGHT_BLUE)) {
                    break;
                }
            }
            //更多bit待添加
        }
        // SPI 传输失败时延迟重试
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
