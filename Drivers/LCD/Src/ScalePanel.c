#include "ScalePanel.h"
#include "WaveformCapture.h"
#include "LCD.h"
#include "FreeRTOS.h"
#include "task.h"

// 顶部黄色标签紧靠右侧面板的左边，上行显示时间，下行显示电压。
#define LABEL_WIDTH  60U
#define LABEL_ROW_H  13U
#define LABEL_X      (LCD_PANEL_X - 8U - LABEL_WIDTH)
#define LABEL_Y      LCD_PANEL_TOP(1U)

// X 轴以秒为单位保存。标签使用 us（微秒）或 ms（毫秒），直接查表即可显示。
static const struct {
    float seconds;
    const char *label;
} xScaleList[] = {
    { 10e-6f, "10us"},   { 20e-6f, "20us"},   { 50e-6f, "50us"},
    {100e-6f, "100us"},  {200e-6f, "200us"},  {500e-6f, "500us"},
    {  1e-3f, "1.00ms"}, {  2e-3f, "2.00ms"}, {  5e-3f, "5.00ms"},
    { 10e-3f, "10ms"},   { 20e-3f, "20ms"},   { 50e-3f, "50ms"},
    {100e-3f, "100ms"},  {200e-3f, "200ms"},  {500e-3f, "500ms"}
};

// Y 轴以伏为单位保存。例如 1e-3f 表示 0.001 V，即 1 mV。
static const struct {
    float volts;
    const char *label;
} yScaleList[] = {
    {  1e-3f, "1mV"},   {  2e-3f, "2mV"},   {  5e-3f, "5mV"},
    { 10e-3f, "10mV"},  { 20e-3f, "20mV"},  { 50e-3f, "50mV"},
    {100e-3f, "100mV"}, {200e-3f, "200mV"}, {500e-3f, "500mV"},
    {1.0f, "1.000V"}
};

enum {
    TIME_COUNT = sizeof(xScaleList) / sizeof(xScaleList[0]),
    VOLTAGE_COUNT = sizeof(yScaleList) / sizeof(yScaleList[0])
};

typedef enum {
    SCALE_NONE = -1,
    SCALE_X = 0,
    SCALE_Y,
    SCALE_AXIS_COUNT
} ScaleCursor;

typedef struct {
    ScaleCursor cursor;
    int timeIndex;
    int voltageIndex;
} ScaleState;

// 只有按键任务修改这三个变量。切换光标不会修改任何档位。
static ScaleState scale = {
    .cursor = SCALE_NONE,
    .timeIndex = 5,     // xScaleList[5] 对应 500 µs/格
    .voltageIndex = 9   // yScaleList[9] 对应 1 V/格
};

/**
 * @brief 按 KEY2 移动光标。无输入参数。
 * @return true 表示需要重绘 x 和 y 的背景色。
 */
bool ScalePanel_Select(void)
{
    // 未选中 (-1) → x (0) → y (1) → x (0)。
    scale.cursor = (scale.cursor + 1) % SCALE_AXIS_COUNT;
    return true;
}

/**
 * @brief 按其他面板键时移走光标。无输入参数。
 * @return 仅原来有光标时返回 true。
 */
bool ScalePanel_Deselect(void)
{
    if (scale.cursor == SCALE_NONE) {
        return false;
    }
    scale.cursor = SCALE_NONE;
    return true;
}

void vScalePanelApplySampleRate(void)
{
    // 横向 8 格，每格的单位是秒。希望 1024 个点刚好覆盖整个时间窗口。
    float secondsPerDiv = xScaleList[scale.timeIndex].seconds;
    float totalSeconds = secondsPerDiv * SCALE_TIME_DIVS;
    float bestSampleRate = WAVEFORM_SAMPLE_COUNT / totalSeconds;
    vWaveformSetSampleRate((uint32_t)(bestSampleRate + 0.5f));
}

/**
 * @brief 按光标位置选择时间表或电压表，沿表移动一档。
 * @param[in] direction 上键为 +1，下键为 -1。
 * @return 调整成功返回 true，未选中或方向无效返回 false。
 */
bool ScalePanel_Adjust(int direction)
{
    if (direction != 1 && direction != -1) {
        return false;
    }

    // 取余前加上档位总数，保证从第 0 档减 1 时能回到最后一档。
    if (scale.cursor == SCALE_X) {
        scale.timeIndex = (scale.timeIndex + direction + TIME_COUNT) % TIME_COUNT;
        vScalePanelApplySampleRate();
        return true;
    }
    if (scale.cursor == SCALE_Y) {
        scale.voltageIndex = (scale.voltageIndex + direction + VOLTAGE_COUNT) % VOLTAGE_COUNT;
        return true;
    }
    return false;
}

/**
 * @brief 同时复制光标和两轴档位，退出临界区后再查表或绘图。无输入参数。
 * @return 同一时刻的面板状态副本。
 */
static ScaleState readScaleState(void)
{
    taskENTER_CRITICAL();
    const ScaleState snapshot = scale;
    taskEXIT_CRITICAL();
    return snapshot;
}

/**
 * @brief 将面板内的档位下标换算为波形绘制需要的数值。无输入参数。
 * @return 每格时间（s）和每格电压（V），与当前光标位置无关。
 */
ScaleSettings ScalePanel_GetSettings(void)
{
    const ScaleState current = readScaleState();
    ScaleSettings settings;
    settings.secondsPerDiv = xScaleList[current.timeIndex].seconds;
    settings.voltsPerDiv = yScaleList[current.voltageIndex].volts;
    return settings;
}

/**
 * @brief 绘制粉色标题和两行灰色背景。无输入参数，仅在清屏后调用。
 * @return 标题和背景都发送成功时返回 true，否则返回 false。
 */
static bool drawScaleFrame(void)
{
    const unsigned top = LCD_PANEL_TOP(SCALE_PANEL_NUMBER);
    bool ok = LCD_DrawTextBox(LCD_PANEL_X, top, LCD_PANEL_WIDTH, LCD_PANEL_TITLE_H,
                              "Scale", 1, LCD_PANEL_INK, LCD_PANEL_PINK);
    if (!ok) {
        return false;
    }

    // LCD_DrawTextBox 最多画 28 像素高，34 像素的正文分两次铺底。
    const unsigned bodyY = top + LCD_PANEL_TITLE_H;
    for (unsigned row = 0; row < 2; ++row) {
        const unsigned y = bodyY + row * LCD_PANEL_ROW_H;
        ok = LCD_DrawTextBox(LCD_PANEL_X, y, LCD_PANEL_WIDTH, LCD_PANEL_ROW_H,
                             "", 1, LCD_PANEL_INK, LCD_PANEL_GRAY);
        if (!ok) {
            return false;
        }
    }
    return true;
}

/**
 * @brief 在同一行并排绘制 x、y，给选中的轴加淡蓝色背景。
 * @param[in] cursor 当前选中的轴，SCALE_NONE 表示两项都显示灰底。
 * @return 两项均成功绘制时返回 true，否则返回 false。
 */
static bool drawScaleCursor(ScaleCursor cursor)
{
    const unsigned y = LCD_PANEL_TOP(SCALE_PANEL_NUMBER) + LCD_PANEL_TITLE_H + 2U;
    const unsigned columnWidth = LCD_PANEL_WIDTH / 2U;
    const char *const names[] = {"x", "y"};

    for (int axis = 0; axis < SCALE_AXIS_COUNT; ++axis) {
        const unsigned x = LCD_PANEL_X + axis * columnWidth + 6U;
        uint16_t background = LCD_PANEL_GRAY;
        if (axis == cursor) {
            background = LCD_PANEL_CURSOR;
        }
        const bool ok = LCD_DrawTextBox(x, y, columnWidth - 12U, LCD_PANEL_ROW_H - 4U,
                                        names[axis], 1, LCD_PANEL_INK, background);
        if (!ok) {
            return false;
        }
    }
    return true;
}

/**
 * @brief 根据本次变化更新光标或标签。多个按键合并成一次事件时，按最新状态绘制。
 * @param[in] fullRefresh 清屏后为 true，此时标题、光标和标签都需要绘制。
 * @return 绘制成功返回 true，失败返回 false，由 LCD 任务重新初始化屏幕。
 */
bool ScalePanel_Draw(bool fullRefresh)
{
    // 只有 LCD 任务使用 displayed，记录上一次成功画到屏幕上的状态。
    static ScaleState displayed;
    const ScaleState current = readScaleState();
    bool ok;

    if (fullRefresh) {
        ok = drawScaleFrame();
        if (!ok) {
            return false;
        }
    }
    if (fullRefresh || current.cursor != displayed.cursor) {
        ok = drawScaleCursor(current.cursor);
        if (!ok) {
            return false;
        }
    }
    if (fullRefresh || current.timeIndex != displayed.timeIndex) {
        const char *timeText = xScaleList[current.timeIndex].label;
        ok = LCD_DrawTextBox(LABEL_X, LABEL_Y, LABEL_WIDTH, LABEL_ROW_H,
                             timeText, 1, LCD_PANEL_INK, LCD_AMBER);
        if (!ok) {
            return false;
        }
    }
    if (fullRefresh || current.voltageIndex != displayed.voltageIndex) {
        const char *voltageText = yScaleList[current.voltageIndex].label;
        ok = LCD_DrawTextBox(LABEL_X, LABEL_Y + LABEL_ROW_H, LABEL_WIDTH, LABEL_ROW_H,
                             voltageText, 1, LCD_PANEL_INK, LCD_AMBER);
        if (!ok) {
            return false;
        }
    }
    displayed = current;
    return true;
}
