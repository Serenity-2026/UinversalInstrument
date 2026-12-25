#ifndef LCD_H
#define LCD_H

#include <stdbool.h>
#include <stdint.h>

#define LCD_WIDTH   320U
#define LCD_HEIGHT  240U
#define LCD_WHITE   0xFFFFU
#define LCD_CYAN    0x4EFFU
#define LCD_AMBER   0xFE00U
#define LCD_LIGHT_BLUE  0x8D9FU
#define LCD_NAVY        0x10EAU
#define LCD_OHM     "\x7F"  // 小字库中为 Ω 保留的单字节编码
// 右侧预留四个面板。编号 1 至 4 从上往下排列，和 KEY1 至 KEY4 对应。
#define LCD_PANEL_WIDTH      72U
#define LCD_PANEL_X          (LCD_WIDTH - LCD_PANEL_WIDTH - 4U)
#define LCD_PANEL_TOP(number) (6U + ((number) - 1U) * 59U)
#define LCD_PANEL_TITLE_H    16U
#define LCD_PANEL_ROW_H      17U
#define LCD_PANEL_PINK       0xFCFFU
#define LCD_PANEL_GRAY       0xCE79U
#define LCD_PANEL_CURSOR     0x87DFU
#define LCD_PANEL_INK        0x1083U

// 事件位只记录需要更新的区域。读数在 DMM 邮箱中，菜单状态由各面板保存。
#define LCD_EVENT_DMM   (1U << 0)  // bit0，右侧万用表档位和读数
#define LCD_EVENT_PWR   (1U << 1)  // bit1，左侧稳压电源电压
#define LCD_EVENT_GENERATOR (1U << 2)  // bit2，右下角信号发生器
#define LCD_EVENT_RUN_MODE  (1U << 3)  // bit3，右上角运行模式
#define LCD_EVENT_SCALE (1U << 4)  // bit4，缩放面板和顶部的时间、电压标签
#define LCD_EVENT_CURSOR (1U << 5) // bit5，游标面板、网格游标和触发线、左上角读数
#define LCD_EVENT_TRIG (1U << 6) // bit6，示波器触发电平
#define LCD_EVENT_WAVEFORM (1U << 7) // bit7，示波器波形
#define LCD_EVENT_ALL   (LCD_EVENT_DMM | LCD_EVENT_PWR | LCD_EVENT_GENERATOR | \
                         LCD_EVENT_RUN_MODE | LCD_EVENT_SCALE | LCD_EVENT_CURSOR | \
                         LCD_EVENT_TRIG | LCD_EVENT_WAVEFORM)

/**
 * @brief 在 LCD 任务中初始化屏幕并清屏。无输入参数，每次调用都会清除原有画面。
 * @return true 表示屏幕可以绘制，false 表示信号量创建失败或通信失败。
 */
bool LCD_Init(void);

/**
 * @brief 在 LCD 任务中发送一行或一列像素，复用已有 DMA 缓冲区。
 * @param[in] x 起点的横坐标，单位为像素。
 * @param[in] y 起点的纵坐标，单位为像素。
 * @param[in] colors RGB565 颜色数组，水平从左往右，垂直从上往下。
 * @param[in] length 数组中的像素个数。
 * @param[in] vertical true 画竖线，false 画横线。
 * @return 成功返回 true，参数无效、越界或传输失败返回 false。
 */
bool LCD_DrawPixelLine(uint16_t x, uint16_t y, const uint16_t *colors,
                       uint16_t length, bool vertical);

/**
 * @brief 在指定矩形内居中绘制单行文字。横屏左上角为原点，坐标从 0 开始。
 * @param[in] x 矩形左边距，单位为像素，向右递增。
 * @param[in] y 矩形上边距，单位为像素，向下递增。
 * @param[in] width 矩形宽度，单位为像素，需要容纳整行文字。
 * @param[in] height 矩形高度，单位为像素，至少为 7 × scale，最多为 28。
 * @param[in] text 以空字符结尾的字符串，只支持驱动字库里的字符。
 * @param[in] scale 字体放大倍数，取 1 至 4。
 * @param[in] color 文字颜色，使用 RGB565 编码。
 * @param[in] background 背景颜色，使用 RGB565 编码，覆盖整个矩形中的旧内容。
 * @return true 表示所有像素已发送，false 表示参数、字符或传输出错。
 */
bool LCD_DrawTextBox(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                     const char *text, uint8_t scale, uint16_t color, uint16_t background);

/**
 * @brief 在屏幕横向中央的 240 像素宽区域内绘制黑底文字。
 * @param[in] y 文字顶边的像素坐标。
 * @param[in] text 要显示的字符串。
 * @param[in] scale 字体放大倍数，取 1 至 4。
 * @param[in] color RGB565 文字颜色。
 * @return true 表示绘制成功，false 表示绘制失败。
 */
bool LCD_DrawCenteredLine(uint16_t y, const char *text, uint8_t scale, uint16_t color);

#endif
