#include "RunModePanel.h"
#include "LCD.h"
#include "FreeRTOS.h"
#include "task.h"

// 本面板只有一个参数。用布尔值记录光标是否可见，模式独立保存。
static bool isSelected = false;
static RunMode currentMode = RUN_MODE_AUTO;

/**
 * @brief 选中模式行。无输入参数。重复按 KEY1 不切换模式。
 * @return 仅第一次显示光标时返回 true，通知 LCD 任务刷新。
 */
bool RunModePanel_Select(void)
{
    if (isSelected) {
        return false;
    }
    isSelected = true;
    return true;
}

/**
 * @brief 按 KEY2、KEY3 或 KEY4 时隐藏光标。无输入参数。
 * @return 光标原本可见时返回 true，需要重绘灰底。
 */
bool RunModePanel_Deselect(void)
{
    if (!isSelected) {
        return false;
    }
    isSelected = false;
    return true;
}

/**
 * @brief 由按键任务切换运行模式。只修改面板设置，不直接控制 ADC。
 * @param[in] direction 上键为 +1，下键为 -1。
 * @return 模式已切换时返回 true，否则返回 false。
 */
bool RunModePanel_Adjust(int direction)
{
    if (!isSelected || (direction != 1 && direction != -1)) {
        return false;
    }

    // 只有两个选项，向上和向下循环的结果相同。
    if (currentMode == RUN_MODE_AUTO) {
        currentMode = RUN_MODE_ONE_SHOT;
    } else {
        currentMode = RUN_MODE_AUTO;
    }
    return true;
}

/**
 * @brief 从任务中读取运行模式。无输入参数。
 * @return 当前模式的副本，未选中面板时仍然有效。
 */
RunMode RunModePanel_GetMode(void)
{
    taskENTER_CRITICAL();
    const RunMode mode = currentMode;
    taskEXIT_CRITICAL();
    return mode;
}

/**
 * @brief 在右上角绘制标题和居中的模式行，淡蓝色表示当前选中。
 * @param[in] fullRefresh 首次启动或屏幕恢复时为 true，按键刷新时为 false。
 * @return 所有绘制成功时返回 true，失败时返回 false 交给 LCD 任务重试。
 */
bool RunModePanel_Draw(bool fullRefresh)
{
    // 面板正文与发生器的两行等高，模式行上下各留相同高度的灰边。
    const unsigned top = LCD_PANEL_TOP(RUN_MODE_PANEL_NUMBER);
    const unsigned bodyY = top + LCD_PANEL_TITLE_H;
    const unsigned modeHeight = 12U;
    const unsigned margin = (2U * LCD_PANEL_ROW_H - modeHeight) / 2U;
    const unsigned modeY = bodyY + margin;

    if (fullRefresh) {
        bool ok = LCD_DrawTextBox(LCD_PANEL_X, top, LCD_PANEL_WIDTH, LCD_PANEL_TITLE_H,
                                  "Run Mode", 1, LCD_PANEL_INK, LCD_PANEL_PINK);
        if (!ok) {
            return false;
        }
        ok = LCD_DrawTextBox(LCD_PANEL_X, bodyY, LCD_PANEL_WIDTH, margin,
                             "", 1, LCD_PANEL_INK, LCD_PANEL_GRAY);
        if (!ok) {
            return false;
        }
        ok = LCD_DrawTextBox(LCD_PANEL_X, modeY + modeHeight, LCD_PANEL_WIDTH, margin,
                             "", 1, LCD_PANEL_INK, LCD_PANEL_GRAY);
        if (!ok) {
            return false;
        }
    }

    // 同时读出光标和模式。退出临界区后再绘图和等待 DMA。
    taskENTER_CRITICAL();
    const bool selected = isSelected;
    const RunMode mode = currentMode;
    taskEXIT_CRITICAL();

    const char *text = "Auto-Run";
    if (mode == RUN_MODE_ONE_SHOT) {
        text = "One-Shot";
    }
    uint16_t background = LCD_PANEL_GRAY;
    if (selected) {
        background = LCD_PANEL_CURSOR;
    }
    return LCD_DrawTextBox(LCD_PANEL_X, modeY, LCD_PANEL_WIDTH, modeHeight,
                           text, 1, LCD_PANEL_INK, background);
}
