#ifndef LCD_H
#define LCD_H

#include <stdbool.h>
#include <stdint.h>

#define LCD_WIDTH   320U
#define LCD_HEIGHT  240U
#define LCD_WHITE   0xFFFFU
#define LCD_CYAN    0x4EFFU
#define LCD_OHM     "\x7F"  // 小字库中为 Ω 保留的单字节编码

// 由 LCD 任务独占。坐标原点在横屏左上角，y 为文字顶边。
bool LCD_Init(void);
bool LCD_DrawCenteredLine(uint16_t y, const char *text, uint8_t scale, uint16_t color);

#endif
