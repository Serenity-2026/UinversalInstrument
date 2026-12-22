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
// 事件位只记录需要更新的区域，具体读数保存在 DMM 邮箱中。
#define LCD_EVENT_DMM   (1U << 0)  // bit0，右侧万用表档位和读数
#define LCD_EVENT_PWR   (1U << 1)  // bit1，左侧稳压电源电压
#define LCD_EVENT_ALL   (LCD_EVENT_DMM | LCD_EVENT_PWR)  // 两个区域的组合

/**
 * @brief 在 LCD 任务中初始化屏幕并清屏。无输入参数，每次调用都会清除原有画面。
 * @return true 表示屏幕可以绘制，false 表示信号量创建失败或通信失败。
 */
bool LCD_Init(void);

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
