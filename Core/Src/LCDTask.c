#include "LCDTask.h"
#include "LCD.h"
#include "RunModePanel.h"
#include "WaveformCapture.h"
#include "ScalePanel.h"
#include "CursorPanel.h"
#include "GeneratorPanel.h"
#include "event_groups.h"
#include "task.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>


// 横屏坐标以左上角为原点。两个框的顶边都在第 208 行（从 0 开始）。
#define STATUS_Y      (LCD_HEIGHT - 32U)
#define STATUS_HEIGHT 16U
#define POWER_X       12U
#define POWER_WIDTH   88U
#define DMM_X         (POWER_X + POWER_WIDTH + 12U)
#define DMM_WIDTH     116U

// 与黄色刻度标签共用中心线。左侧游标读数在 x=169 结束，网格从 y=50 开始。
#define TRIG_X        (LCD_PANEL_X - 73U)
#define TRIG_Y        34U
#define TRIG_WIDTH    70U
#define TRIG_HEIGHT   13U

// 任务创建事件组后，中断才能使用这个句柄。任务启动前它的值为 NULL。
static EventGroupHandle_t volatile lcdEventGroup;
static volatile bool retryWaveform;

// 右侧面板共用同一套按键分派逻辑。前三个函数由按键任务调用，draw 只由 LCD 任务调用。
typedef struct {
    EventBits_t eventBit;
    bool (*select)(void);
    bool (*deselect)(void);
    bool (*adjust)(int direction);
    bool (*draw)(bool fullRefresh);
} Panel;

// 新面板在此注册，并在 LCD.h 的 LCD_EVENT_ALL 中加入独立事件位。
// 下标 0 留空，使 KEY1 至 KEY4 和下标直接对应。
static const Panel panels[5] = {
    [RUN_MODE_PANEL_NUMBER] = {
        .eventBit = LCD_EVENT_RUN_MODE,
        .select = RunModePanel_Select,
        .deselect = RunModePanel_Deselect,
        .adjust = RunModePanel_Adjust,
        .draw = RunModePanel_Draw
    },
    [SCALE_PANEL_NUMBER] = {
        .eventBit = LCD_EVENT_SCALE,
        .select = ScalePanel_Select,
        .deselect = ScalePanel_Deselect,
        .adjust = ScalePanel_Adjust,
        .draw = ScalePanel_Draw
    },
    [CURSOR_PANEL_NUMBER] = {
        .eventBit = LCD_EVENT_CURSOR,
        .select = CursorPanel_Select,
        .deselect = CursorPanel_Deselect,
        .adjust = CursorPanel_Adjust,
        .draw = CursorPanel_Draw
    },
    [GENERATOR_PANEL_NUMBER] = {
        .eventBit = LCD_EVENT_GENERATOR,
        .select = GeneratorPanel_Select,
        .deselect = GeneratorPanel_Deselect,
        .adjust = GeneratorPanel_Adjust,
        .draw = GeneratorPanel_Draw
    }
};
static const Panel *activePanel;  // 仅按键任务使用，NULL 表示没有选中的面板。

/**
 * @brief 在按键任务中切换面板，同一个键重复按下时只移动面板内的光标。
 * @param[in] number 按键编号 1 至 4。未注册的按键只移除原面板的光标。
 * @return 无返回值。新旧面板的刷新位合并后一次发送。
 */
void vLCDSelectPanel(unsigned number)
{
    //检查按键编号，有效编号从 1 开始。
    const unsigned maxKeyNumber = sizeof(panels) / sizeof(panels[0]) - 1U;
    if (number < 1 || number > maxKeyNumber) {
        return;
    }

    // 找到本次按键对应的面板。事件位为 0 表示这个键还没有绑定面板。
    // 例如按下 KEY4 时，nextPanel 指向发生器面板。按下未绑定的键时它保持为 NULL。
    const Panel *nextPanel = NULL;
    if (panels[number].eventBit != 0) {
        nextPanel = &panels[number];
    }

    // 如果已激活的panel!=按下的panel，说明需要取消选中，重绘2个面板，这里把现在的面板添加到重绘；等于则跳过此判断
    EventBits_t refreshBits = 0;
    if (activePanel != NULL && activePanel != nextPanel) {
        const bool oldPanelChanged = activePanel->deselect();
        if (oldPanelChanged) {
            refreshBits |= activePanel->eventBit;
        }
    }

    // 把按下的面板加入重绘，记住当前面板，供上下键调整参数。
    activePanel = nextPanel;
    if (activePanel != NULL) {
        // 对发生器而言，这里调用 GeneratorPanel_Select()。
        // 第一次按 KEY4 选中波形，继续按 KEY4 则在波形和频率之间切换。
        const bool currentPanelChanged = activePanel->select();
        if (currentPanelChanged) {
            refreshBits |= activePanel->eventBit;
        }
    }

    // 前面的 |= 保留了所有需要重绘的面板位，这里一次通知 LCD 任务。
    // 如果事件组还没创建，LCD 任务启动时会按最新状态绘制所有面板。
    if (refreshBits != 0 && lcdEventGroup != NULL) {
        xEventGroupSetBits(lcdEventGroup, refreshBits);
    }
}

/**
 * @brief 将上下键交给当前面板，参数发生变化时请求局部刷新。
 * @param[in] direction 上键为 +1，下键为 -1。
 * @return 无返回值。按键任务不等待 SPI 或 DMA。
 */
void vLCDAdjustPanel(int direction)
{
    if (activePanel == NULL) {
        return;
    }
    const bool changed = activePanel->adjust(direction);
    if (changed && activePanel == &panels[RUN_MODE_PANEL_NUMBER]) {
        // 单次采集完成后 EXTI3 已关闭，切回自动模式时恢复等待触发。
        if (RunModePanel_GetMode() == RUN_MODE_AUTO) {
            vWaveformResumeIfHeld();
        }
    }
    if (changed && lcdEventGroup != NULL) {
        EventBits_t refreshBits = activePanel->eventBit;
        // 调整单位时，除了需要重绘自身外，游标面板、网格上的游标线和左上角读数也需要重新绘制
        if (activePanel == &panels[SCALE_PANEL_NUMBER]) {
            // 单次模式即使没有下一帧，也要按新刻度重画已有波形。
            refreshBits |= LCD_EVENT_CURSOR | LCD_EVENT_WAVEFORM;
        }
        xEventGroupSetBits(lcdEventGroup, refreshBits);
    }
}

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

// 中断和 LCD 任务共用相同的取整规则。负值有效，INT_MIN 单独表示无读数。
static int triggerCentivolts(float volts)
{
    // Trig:-9.99V 占 67 像素。异常值不能让文本越界导致整屏反复重启。
    if (!isfinite(volts) || fabsf(volts) > 9.99f) {
        return INT_MIN;
    }
    const int magnitude = (int)(fabsf(volts) * 100.0f + 0.5f);
    return volts < 0.0f ? -magnitude : magnitude;
}

void vLCDNotifyWaveformFromISR(void)
{
    // LCD 启动时会主动刷新全部区域，包括启动前就已采集完成的波形。
    if (lcdEventGroup == NULL) {
        return;
    }

    BaseType_t woken = pdFALSE;
    // 事件位只表示有新波形，多帧可以合并为一次刷新。中断中不复制数据、不画图。
    retryWaveform = xEventGroupSetBitsFromISR(lcdEventGroup, LCD_EVENT_WAVEFORM, &woken) != pdPASS;
    portYIELD_FROM_ISR(woken);
}

/**
 * @brief 在 ADC 的 DMA 完成中断中判断哪些显示内容发生变化，并请求设置事件位。
 * @param[in] data 指向刚写入邮箱的 DmmData，包含档位、万用表读数、电源电压和触发电平。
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
    static float lastTriggerVolts;
    // 合并变化区域，事件队列满时保留以便下次重试。
    static EventBits_t pending;
    static bool hadVdda;

    // 单次采集可能早于第一次有效的 VDDA，也可能遇到事件队列满。
    // 借 ADC1 的周期性通知补发，避免一直等不到下一次 ADC3 触发。
    const bool hasVdda = isfinite(data->vdda) && data->vdda > 0.0f;
    if (retryWaveform || (hasVdda && !hadVdda)) {
        pending |= LCD_EVENT_WAVEFORM;
        retryWaveform = false;
    }
    hadVdda = hasVdda;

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
    // 细档位下不足 0.01 V 也可能跨过多个像素，网格和文字分别判断。
    if (first || (data->vTrig != lastTriggerVolts &&
                  (isfinite(data->vTrig) || isfinite(lastTriggerVolts)))) {
        pending |= LCD_EVENT_CURSOR;
    }
    if (first || triggerCentivolts(data->vTrig) != triggerCentivolts(lastTriggerVolts)) {
        pending |= LCD_EVENT_TRIG;
    }
    first = false;
    lastRange = data->range;
    lastReading = reading;
    lastPower = power;
    lastTriggerVolts = data->vTrig;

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

// 先取整再判断正负，避免接近零时显示 -0.00V。
static void formatTrigger(char *out, size_t capacity, float volts)
{
    const int value = triggerCentivolts(volts);
    if (value == INT_MIN) {
        sniprintf(out, capacity, "Trig:--V");
        return;
    }
    const int magnitude = value < 0 ? -value : value;
    const char sign = value < 0 ? '-' : (value > 0 ? '+' : ' ');
    sniprintf(out, capacity, "Trig:%c%d.%02dV", sign, magnitude / 100, magnitude % 100);
}

/**
 * @brief 用同一份邮箱快照更新触发线、触发电平和底部两个读数。
 * @param[in] bits 本次收到的 LCD 刷新事件位。
 * @return true 表示刷新完成或无需更新，false 表示绘制失败。
 */
static bool drawReadings(EventBits_t bits)
{
    if (!(bits & (LCD_EVENT_PWR | LCD_EVENT_DMM | LCD_EVENT_TRIG | LCD_EVENT_CURSOR))) {
        return true;
    }
    const DmmData data = xGetDmmData();
    if (bits & LCD_EVENT_CURSOR) {
        vCursorPanelSetTriggerVoltage(data.vTrig);
    }
    if (bits & LCD_EVENT_TRIG) {
        char trigger[16];
        formatTrigger(trigger, sizeof(trigger), data.vTrig);
        if (!LCD_DrawTextBox(TRIG_X, TRIG_Y, TRIG_WIDTH, TRIG_HEIGHT,
                             trigger, 1, LCD_CYAN, 0)) {
            return false;
        }
    }
    if (bits & LCD_EVENT_PWR) {
        char power[16];
        formatPower(power, sizeof(power), data.vPwr);
        if (!LCD_DrawTextBox(POWER_X, STATUS_Y, POWER_WIDTH, STATUS_HEIGHT,
                             power, 1, LCD_NAVY, LCD_LIGHT_BLUE)) {
            return false;
        }
    }
    if (bits & LCD_EVENT_DMM) {
        char reading[24];
        formatReading(reading, sizeof(reading), data);
        if (!LCD_DrawTextBox(DMM_X, STATUS_Y, DMM_WIDTH, STATUS_HEIGHT,
                             reading, 1, LCD_NAVY, LCD_LIGHT_BLUE)) {
            return false;
        }
    }
    return true;
}

/**
 * @brief 按各面板的事件位分派绘制请求，允许一次刷新多个面板。
 * @param[in] bits 本次收到的 LCD 刷新事件位。
 * @param[in] fullRefresh 清屏后第一次绘制传 true，要求面板同时补画静态内容。
 * @return true 表示绘制完成或无需更新，false 表示有面板绘制失败。
 */
static bool drawPanels(EventBits_t bits, bool fullRefresh)
{
    for (unsigned i = 1; i < sizeof(panels) / sizeof(panels[0]); ++i) {
        if ((bits & panels[i].eventBit) == 0) {
            continue;
        }
        const bool ok = panels[i].draw(fullRefresh);
        if (!ok) {
            return false;
        }
    }
    return true;
}

static bool bDrawWaveform(void)
{
    // 1024 个采样点占 2048 字节，放在静态区，避免占满 LCD 任务栈。
    static uint16_t samples[WAVEFORM_SAMPLE_COUNT];
    const DmmData data = xGetDmmData();
    if (!isfinite(data.vdda) || data.vdda <= 0.0f) {
        return true;
    }

    // 复制期间如果换帧，保留上一幅图。新帧完成时会再次发出刷新事件。
    float sampleRate;
    if (!bWaveformCopyLatest(samples, &sampleRate)) {
        return true;
    }
    return bCursorPanelDrawWaveform(samples, data.vdda, sampleRate);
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
        // 首次启动和故障恢复时，屏幕已清空，重画所有读数和面板。
        bool fullRefresh = true;
        xEventGroupSetBits(lcdEventGroup, LCD_EVENT_ALL);
        for (;;) {
            const EventBits_t bits = xEventGroupWaitBits(
                lcdEventGroup, LCD_EVENT_ALL, pdTRUE, pdFALSE, portMAX_DELAY);
            // 先更新网格、游标和触发线，再把最新一帧画在同一块网格上。
            if (!drawReadings(bits) || !drawPanels(bits, fullRefresh)) {
                break;
            }
            if ((bits & LCD_EVENT_WAVEFORM) && !bDrawWaveform()) {
                break;
            }
            fullRefresh = false;
        }
        // SPI 传输失败时延迟重试
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
