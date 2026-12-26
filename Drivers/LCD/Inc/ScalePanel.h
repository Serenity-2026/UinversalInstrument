#ifndef SCALE_PANEL_H
#define SCALE_PANEL_H

#include <stdbool.h>

#define SCALE_PANEL_NUMBER 2U  // 右侧第二个面板，对应 KEY2
#define SCALE_TIME_DIVS 8U     // 波形区横向格数，采样和绘图共用

// 供波形绘制使用。数值表示一格的实际大小，与标签使用的显示单位无关。
typedef struct {
    float secondsPerDiv;  // 横向每格时间，单位 s
    float voltsPerDiv;    // 纵向每格电压，单位 V
} ScaleSettings;

/**
 * @brief 按 KEY2 首次选中 x，之后在 x 和 y 之间循环。无输入参数。
 * @return true 表示光标位置改变，需要刷新面板。
 */
bool ScalePanel_Select(void);

/**
 * @brief 离开面板时隐藏光标，保留两轴档位和顶部标签。无输入参数。
 * @return 光标原先可见时返回 true，否则返回 false。
 */
bool ScalePanel_Deselect(void);

/**
 * @brief 只调整光标所在轴的每格数值，最高档和最低档首尾相接。
 * @param[in] direction 上键传 +1 增大每格数值，下键传 -1 减小每格数值。
 * @return 档位改变返回 true，未选中或方向无效返回 false。
 */
bool ScalePanel_Adjust(int direction);

// 上电和调整 X 轴时，按当前时间档位设置示波器采样率。
void vScalePanelApplySampleRate(void);

/**
 * @brief 从任务中读取当前缩放设置。无输入参数。
 * @return 横向每格秒数和纵向每格伏数的副本。
 */
ScaleSettings ScalePanel_GetSettings(void);

/**
 * @brief 由 LCD 任务更新右侧面板和顶部两行标签。
 * @param[in] fullRefresh 首次启动或清屏后传 true，平时传 false 只画变化的部分。
 * @return 绘制成功返回 true，任一绘制失败返回 false。
 */
bool ScalePanel_Draw(bool fullRefresh);

#endif
