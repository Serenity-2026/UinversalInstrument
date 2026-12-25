#ifndef RUN_MODE_PANEL_H
#define RUN_MODE_PANEL_H

#include <stdbool.h>

#define RUN_MODE_PANEL_NUMBER 1U  // 右上角面板，对应 KEY1

typedef enum {
    RUN_MODE_AUTO,      // Auto-Run，连续采集并更新波形
    RUN_MODE_ONE_SHOT   // One-Shot，采集一帧后保持波形
} RunMode;

/**
 * @brief 按 KEY1 选中运行模式。无输入参数。
 * @return 光标从隐藏变为可见时返回 true，已经选中时返回 false。
 */
bool RunModePanel_Select(void);

/**
 * @brief 离开面板时隐藏光标，保留当前模式。无输入参数。
 * @return 光标从可见变为隐藏时返回 true，原本未选中时返回 false。
 */
bool RunModePanel_Deselect(void);

/**
 * @brief 在 Auto-Run 和 One-Shot 之间切换。
 * @param[in] direction 上键传 +1，下键传 -1。只有两项，两个方向都切换到另一项。
 * @return 模式改变时返回 true，面板未选中或方向无效时返回 false。
 */
bool RunModePanel_Adjust(int direction);

/**
 * @brief 供按键任务和 ADC3 的 DMA 完成中断读取运行模式。
 * @return 当前模式 RUN_MODE_AUTO 或 RUN_MODE_ONE_SHOT。读取不会改变模式。
 */
RunMode RunModePanel_GetMode(void);

/**
 * @brief 由 LCD 任务绘制运行模式面板。
 * @param[in] fullRefresh 清屏后传 true 补画标题和底色，平时传 false 只更新模式行。
 * @return 绘制成功返回 true，任一 LCD 传输失败返回 false。
 */
bool RunModePanel_Draw(bool fullRefresh);

#endif
