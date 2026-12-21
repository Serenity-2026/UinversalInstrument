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

// 由 LCD 任务独占。坐标原点在横屏左上角。
bool LCD_Init(void);
// 在指定矩形内居中绘制文字，背景覆盖整个矩形，防止短读数残留旧字符。
bool LCD_DrawTextBox(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                     const char *text, uint8_t scale, uint16_t color, uint16_t background);
bool LCD_DrawCenteredLine(uint16_t y, const char *text, uint8_t scale, uint16_t color);

#endif
