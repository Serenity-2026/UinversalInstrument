#include "GeneratorPanel.h"
#include "LCD.h"
#include "FreeRTOS.h"
#include "task.h"

// 光标位置只在发生器面板内使用。可选参数从 0 连续编号，顺序与屏幕上的行一致。
typedef enum {
    GEN_CURSOR_NONE = -1,  // 未选中，隐藏光标
    GEN_CURSOR_SHAPE = 0,  // 第一行，调节波形
    GEN_CURSOR_FREQUENCY,  // 第二行，调节频率
    GEN_CURSOR_COUNT       // 可选参数总数，放在最后，用于光标循环和绘制
} GeneratorCursor;

static GeneratorCursor cursorPos = GEN_CURSOR_NONE;

// 发生器参数由按键任务修改。上电默认关闭输出，预设频率为 1 kHz。
static GeneratorConfig generatorConfig = {
    .shape = GENERATOR_OFF,
    .frequencyIndex = GENERATOR_FREQ_1KHZ
};

static const char *const shapeNames[GENERATOR_SHAPE_COUNT] = {
    [GENERATOR_OFF]      = "OFF",
    [GENERATOR_SIN]      = "Sin",
    [GENERATOR_SQUARE]   = "Square",
    [GENERATOR_TRIANGLE] = "Triangle"
};

// 用同一个档位下标查出实际频率和屏幕文字，确保二者对应。
static const struct {
    uint16_t hz;
    const char *label;
} frequencies[GENERATOR_FREQ_COUNT] = {
    [GENERATOR_FREQ_50HZ]  = {  50, "50Hz"},
    [GENERATOR_FREQ_100HZ] = { 100, "100Hz"},
    [GENERATOR_FREQ_200HZ] = { 200, "200Hz"},
    [GENERATOR_FREQ_500HZ] = { 500, "500Hz"},
    [GENERATOR_FREQ_1KHZ]  = {1000, "1.000kHz"}
};

/**
 * @brief 按 KEY4 选中面板或移动光标。无输入参数。
 * @return 每次光标都会移动，返回 true 通知 LCD 任务刷新。
 */
bool GeneratorPanel_Select(void)
{
    // 未选中 (-1) → 波形 (0) → 频率 (1) → 波形 (0)。
    cursorPos = (cursorPos + 1) % GEN_CURSOR_COUNT;
    return true;
}

/**
 * @brief 隐藏光标，保留当前波形和频率。无输入参数。
 * @return 原先有光标时返回 true，需要重绘。原先已隐藏时返回 false。
 */
bool GeneratorPanel_Deselect(void)
{
    if (cursorPos == GEN_CURSOR_NONE) {
        return false;
    }
    cursorPos = GEN_CURSOR_NONE;
    return true;
}

/**
 * @brief 按当前光标位置循环切换波形或频率，关闭状态下也可以预设频率。
 * @param[in] direction 上键为 +1，下键为 -1。
 * @return true 表示参数已修改，false 表示忽略这次操作。
 */
bool GeneratorPanel_Adjust(int direction)
{
    if (direction != 1 && direction != -1) {
        return false;
    }

    // 从下标 0 向前切换时，nextIndex 为 -1。取余前加上选项总数即可回到最后一项。
    int nextIndex;
    switch (cursorPos) {
    case GEN_CURSOR_SHAPE:
        // 下键依次选择 OFF、正弦波、方波、三角波，上键反向切换。
        nextIndex = (int)generatorConfig.shape - direction;
        generatorConfig.shape = (nextIndex + GENERATOR_SHAPE_COUNT) % GENERATOR_SHAPE_COUNT;
        return true;

    case GEN_CURSOR_FREQUENCY:
        // 上键升一档，下键降一档。最高档和最低档首尾相接。
        nextIndex = (int)generatorConfig.frequencyIndex + direction;
        generatorConfig.frequencyIndex = (nextIndex + GENERATOR_FREQ_COUNT) % GENERATOR_FREQ_COUNT;
        return true;

    default:
        return false;  // 未选中时忽略上下键。
    }
}

/**
 * @brief 从任务中读取发生器参数。无输入参数，读取过程与光标位置无关。
 * @return 当前波形和实际频率（Hz）的副本。OFF 时仍返回预设频率。
 */
GeneratorSettings GeneratorPanel_GetSettings(void)
{
    taskENTER_CRITICAL();
    const GeneratorConfig config = generatorConfig;
    taskEXIT_CRITICAL();

    return (GeneratorSettings){
        .shape = config.shape,
        .frequencyHz = frequencies[config.frequencyIndex].hz
    };
}

/**
 * @brief 用一份状态副本绘制两行，避免两次 DMA 发送之间发生按键导致光标错位。
 * @param[in] fullRefresh 首次启动或屏幕恢复时传 true，正常刷新传 false。
 * @return true 表示绘制成功，false 表示需要由 LCD 任务处理绘制失败。
 */
bool GeneratorPanel_Draw(bool fullRefresh)
{
    // 一次复制光标和参数，保证两行显示同一时刻的状态。退出临界区后再绘图、等待 DMA。
    taskENTER_CRITICAL();
    const GeneratorCursor selectedRow = cursorPos;
    const GeneratorConfig config = generatorConfig;
    taskEXIT_CRITICAL();

    const unsigned top = LCD_PANEL_TOP(GENERATOR_PANEL_NUMBER);
    const char *const labels[GEN_CURSOR_COUNT] = {
        [GEN_CURSOR_SHAPE]     = shapeNames[config.shape],
        [GEN_CURSOR_FREQUENCY] = frequencies[config.frequencyIndex].label
    };

    if (fullRefresh && !LCD_DrawTextBox(LCD_PANEL_X, top, LCD_PANEL_WIDTH, LCD_PANEL_TITLE_H,
                                        "Generator", 1, LCD_PANEL_INK, LCD_PANEL_PINK)) {
        return false;
    }
    for (int row = 0; row < GEN_CURSOR_COUNT; ++row) {
        const unsigned y = top + LCD_PANEL_TITLE_H + row * LCD_PANEL_ROW_H;
        // 首次铺满灰底。之后只覆盖内侧文字框，保留左右 6 像素、上下 2 像素灰边。
        if (fullRefresh && !LCD_DrawTextBox(LCD_PANEL_X, y, LCD_PANEL_WIDTH, LCD_PANEL_ROW_H,
                                            "", 1, LCD_PANEL_INK, LCD_PANEL_GRAY)) {
            return false;
        }
        const uint16_t background = row == selectedRow ? LCD_PANEL_CURSOR : LCD_PANEL_GRAY;
        if (!LCD_DrawTextBox(LCD_PANEL_X + 6U, y + 2U, LCD_PANEL_WIDTH - 12U, LCD_PANEL_ROW_H - 4U,
                             labels[row], 1, LCD_PANEL_INK, background)) {
            return false;
        }
    }
    return true;
}
