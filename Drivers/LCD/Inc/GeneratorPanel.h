#ifndef GENERATOR_PANEL_H
#define GENERATOR_PANEL_H

#include <stdbool.h>
#include <stdint.h>

#define GENERATOR_PANEL_NUMBER 4U

// 波形按下键的切换顺序排列，上键按相反顺序切换。
typedef enum {          
    GENERATOR_OFF,          // 关闭输出
    GENERATOR_SIN,          // 正弦波
    GENERATOR_SQUARE,       // 方波
    GENERATOR_TRIANGLE,     // 三角波
    GENERATOR_SHAPE_COUNT   // 选项总数，包含 OFF，用于循环切换和定义数组长度
} GeneratorShape;

// 频率枚举表示档位下标。例如 GENERATOR_FREQ_100HZ 的值为 1，对应 100 Hz。
typedef enum {
    GENERATOR_FREQ_50HZ = 0,
    GENERATOR_FREQ_100HZ,
    GENERATOR_FREQ_200HZ,
    GENERATOR_FREQ_500HZ,
    GENERATOR_FREQ_1KHZ,
    GENERATOR_FREQ_COUNT   // 频率档位总数，仅用于循环切换和定义数组长度
} GeneratorFrequencyIndex;

// 面板保存的发生器参数。移动光标或取消选中时，这两个参数保持不变。
typedef struct {
    GeneratorShape shape;
    GeneratorFrequencyIndex frequencyIndex;
} GeneratorConfig;

// 对外读取时将档位换算成 Hz，调用者无需了解面板的频率表。
typedef struct {
    GeneratorShape shape;
    uint16_t frequencyHz;  // OFF 时仍保留频率，切回波形时继续使用。
} GeneratorSettings;

// 前三个接口由按键任务调用。LCDTask.c 根据返回值统一设置重绘事件位。
/**
 * @brief 首次选中波形，再次按键时在波形和频率之间循环。无输入参数。
 * @return true 表示光标已移动，需要刷新面板。
 */
bool GeneratorPanel_Select(void);

/**
 * @brief 隐藏光标，保留波形和频率。无输入参数。
 * @return 光标从可见变为隐藏时返回 true，原本就未选中时返回 false。
 */
bool GeneratorPanel_Deselect(void);

/**
 * @brief 循环调整光标指向的参数。
 * @param[in] direction 上键传 +1，下键传 -1。上键选前一个波形或提高频率。
 * @return 参数发生变化时返回 true。未选中或方向无效时返回 false。
 */
bool GeneratorPanel_Adjust(int direction);

/**
 * @brief 在任务中读取当前输出设置，供后续信号发生器驱动使用。无输入参数。
 * @return 波形和频率的副本，频率单位为 Hz。此接口不操作硬件。
 */
GeneratorSettings GeneratorPanel_GetSettings(void);

/**
 * @brief 由 LCD 任务绘制右下角的信号发生器面板。
 * @param[in] fullRefresh 清屏后传 true，绘制标题和底色。普通按键刷新传 false。
 * @return 所有绘制成功时返回 true，任一绘制失败时返回 false。
 */
bool GeneratorPanel_Draw(bool fullRefresh);

#endif
