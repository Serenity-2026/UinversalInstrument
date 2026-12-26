#ifndef CURSOR_PANEL_H
#define CURSOR_PANEL_H

#include <stdbool.h>
#include <stdint.h>

#define CURSOR_PANEL_NUMBER 3U  // 右侧第三个面板，对应 KEY3

/**
 * @brief 首次按 KEY3 选中 x1，随后在 x1、x2、y1、y2 之间循环。无输入参数。
 * @return true 表示需要更新面板高亮。
 */
bool CursorPanel_Select(void);

/**
 * @brief 切换到其他面板时移除高亮，保留四条游标线及其读数。无输入参数。
 * @return 原先有选中项时返回 true，否则返回 false。
 */
bool CursorPanel_Deselect(void);

/**
 * @brief 移动选中的游标一个像素，允许两条同轴游标交叉或重合。
 * @param[in] direction 波轮向上传 +1（向右或向上），向下传 -1（向左或向下）。
 * @return 成功移动时返回 true，未选中、方向无效或到达边界时返回 false。
 */
bool CursorPanel_Adjust(int direction);

// 仅供 LCD 任务调用。下一次绘制按纵轴档位定位触发线，NAN 表示暂时没有有效读数。
void vCursorPanelSetTriggerVoltage(float volts);

// 由 LCD 任务调用，使用 ADC3 一帧原始值、该帧采样率（Hz）和 ADC1 算出的 VDDA 更新波形。
bool bCursorPanelDrawWaveform(const uint16_t *samples, float vdda, float sampleRate);

/**
 * @brief 在 LCD 任务中更新面板、网格游标、触发线和左上角读数。
 * @param[in] fullRefresh 首次启动或清屏后传 true，平时传 false 只更新变化的部分。
 * @return 所有绘制成功返回 true，任一传输失败返回 false。
 */
bool CursorPanel_Draw(bool fullRefresh);

#endif
