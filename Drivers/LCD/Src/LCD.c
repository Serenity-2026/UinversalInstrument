#include "LCD.h"
#include "main.h"
#include "task.h"
#include "semphr.h"
#include <string.h>

extern SPI_HandleTypeDef hspi1;
static SemaphoreHandle_t dmaDone;

// 每批最多 60 列、高 28 像素。复用这块缓冲区清屏、刷新文字。
#define BLOCK_WIDTH 60U
#define MAX_SCALE 4U
#define FONT_HEIGHT 7U
#define MAX_BOX_HEIGHT (FONT_HEIGHT * MAX_SCALE)
static uint8_t pixels[BLOCK_WIDTH * MAX_BOX_HEIGHT * 2U];

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
    if (hspi == &hspi1 && dmaDone != NULL) {
        BaseType_t woken = pdFALSE;
        xSemaphoreGiveFromISR(dmaDone, &woken);
        portYIELD_FROM_ISR(woken);
    }
}

// 短命令和参数直接发送，像素数据通过 DMA 发送。
static bool sendCommand(uint8_t cmd, const uint8_t *args, uint16_t count)
{
    HAL_GPIO_WritePin(LCD_RS_GPIO_Port, LCD_RS_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin, GPIO_PIN_RESET);
    bool ok = HAL_SPI_Transmit(&hspi1, &cmd, 1, 20) == HAL_OK;
    if (ok && count != 0) {
        HAL_GPIO_WritePin(LCD_RS_GPIO_Port, LCD_RS_Pin, GPIO_PIN_SET);
        ok = HAL_SPI_Transmit(&hspi1, args, count, 20) == HAL_OK;
    }
    HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin, GPIO_PIN_SET);
    return ok;
}

static bool sendPixels(uint16_t bytes)
{
    HAL_GPIO_WritePin(LCD_RS_GPIO_Port, LCD_RS_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin, GPIO_PIN_RESET);
    bool ok = HAL_SPI_Transmit_DMA(&hspi1, pixels, bytes) == HAL_OK &&
              xSemaphoreTake(dmaDone, pdMS_TO_TICKS(100)) == pdTRUE;
    if (!ok) {
        HAL_SPI_Abort(&hspi1);
        // 清掉可能迟到的完成信号，避免下次传输提前复用像素缓冲区。
        xSemaphoreTake(dmaDone, 0);
    }
    HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin, GPIO_PIN_SET);
    return ok;
}

static bool setRange(uint8_t cmd, uint16_t start, uint16_t end)
{
    const uint8_t args[] = {start >> 8, start & 0xFF, end >> 8, end & 0xFF};
    return sendCommand(cmd, args, sizeof(args));
}

// 沿用板上 ST7789 的默认扫描方向，横屏 x 对应行，y 对应反向的列。
static bool startWrite(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    return setRange(0x2B, x, x + w - 1) &&
           setRange(0x2A, LCD_HEIGHT - y - h, LCD_HEIGHT - 1 - y) &&
           sendCommand(0x2C, NULL, 0);
}

bool LCD_Init(void)
{
    if (dmaDone == NULL) {
        dmaDone = xSemaphoreCreateBinary();
        if (dmaDone == NULL) {
            return false;
        }
    }

    HAL_GPIO_WritePin(LCDBackLight_GPIO_Port, LCDBackLight_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LCDRst_GPIO_Port, LCDRst_Pin, GPIO_PIN_RESET);
    vTaskDelay(pdMS_TO_TICKS(20));
    HAL_GPIO_WritePin(LCDRst_GPIO_Port, LCDRst_Pin, GPIO_PIN_SET);
    vTaskDelay(pdMS_TO_TICKS(140));
    if (!sendCommand(0x11, NULL, 0)) {  // 退出睡眠
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(140));

    const uint8_t rgb565 = 0x55;
    if (!sendCommand(0x3A, &rgb565, 1) ||
        !startWrite(0, 0, LCD_WIDTH, LCD_HEIGHT)) {
        return false;
    }

    // 背光打开之前清屏一次，以后只更新发生变化的文字行。
    memset(pixels, 0, sizeof(pixels));
    uint32_t remaining = LCD_WIDTH * LCD_HEIGHT * 2U;
    while (remaining != 0) {
        uint16_t n = remaining > sizeof(pixels) ? sizeof(pixels) : remaining;
        if (!sendPixels(n)) {
            return false;
        }
        remaining -= n;
    }
    if (!sendCommand(0x29, NULL, 0)) {
        return false;
    }
    HAL_GPIO_WritePin(LCDBackLight_GPIO_Port, LCDBackLight_Pin, GPIO_PIN_SET);
    return true;
}

// 5×7 点阵，每个字节代表一列，最低位在上。
static const uint8_t *glyph(char c)
{
    static const char alphabet[] = "0123456789.- RANGEVMkOL" LCD_OHM "PWDwr:";
    static const uint8_t font[][5] = {
        {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
        {0x42,0x61,0x51,0x49,0x46}, {0x22,0x41,0x49,0x49,0x36},
        {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
        {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
        {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E},
        {0x60,0x00,0x00,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08},
        {0x00,0x00,0x00,0x00,0x00}, {0x7F,0x09,0x19,0x29,0x46}, // 空格 R
        {0x7E,0x09,0x09,0x09,0x7E}, {0x7F,0x02,0x04,0x08,0x7F}, // A N
        {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x49,0x49,0x49,0x41}, // G E
        {0x1F,0x20,0x40,0x20,0x1F}, {0x7F,0x02,0x0C,0x02,0x7F}, // V M
        {0x7F,0x10,0x28,0x44,0x00}, {0x3E,0x41,0x41,0x41,0x3E}, // k O
        {0x7F,0x40,0x40,0x40,0x40}, {0x5E,0x61,0x01,0x61,0x5E}, // L Ω
        {0x7F,0x09,0x09,0x09,0x06}, {0x3F,0x40,0x38,0x40,0x3F}, // P W
        {0x7F,0x41,0x41,0x22,0x1C}, {0x3C,0x40,0x30,0x40,0x3C}, // D w
        {0x7C,0x08,0x04,0x04,0x08}, {0x36,0x00,0x00,0x00,0x00}, // r :
    };
    _Static_assert(sizeof(alphabet) - 1 == sizeof(font) / sizeof(font[0]), "font");
    const char *p = strchr(alphabet, c);
    return p ? font[p - alphabet] : NULL;
}

static unsigned glyphWidth(char c)
{
    if (c == '.' || c == ':') return 1;
    if (c == ' ') return 3;
    return 5;
}

bool LCD_DrawTextBox(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                     const char *text, uint8_t scale, uint16_t color, uint16_t background)
{
    const unsigned textHeight = FONT_HEIGHT * scale;
    if (!text || !scale || !width || height < textHeight || height > MAX_BOX_HEIGHT ||
        x + width > LCD_WIDTH || y + height > LCD_HEIGHT) {
        return false;
    }
    // 先把文字排成单色列，再按屏幕的扫描方向展开为 RGB565。
    uint8_t columns[LCD_WIDTH] = {0};
    const unsigned gap = scale == 1 ? 2 : scale;
    unsigned textWidth = 0;
    for (const char *p = text; *p; ++p) {
        if (p != text) textWidth += gap;
        textWidth += glyphWidth(*p) * scale;
        if (textWidth > width) return false;
    }
    unsigned offset = (width - textWidth) / 2U;
    const unsigned top = (height - textHeight) / 2U;
    for (const char *p = text; *p; ++p) {
        const uint8_t *g = glyph(*p);
        if (!g) {
            return false;
        }
        for (unsigned j = 0; j < glyphWidth(*p); ++j) {
            memset(&columns[offset], g[j], scale);
            offset += scale;
        }
        offset += gap;
    }

    if (!startWrite(x, y, width, height)) {
        return false;
    }
    unsigned index = 0;
    for (unsigned col = 0; col < width; ++col) {
        for (int row = height - 1; row >= 0; --row) {
            uint16_t value = background;
            if ((unsigned)row >= top && (unsigned)row < top + textHeight &&
                (columns[col] & (1U << ((row - top) / scale)))) {
                value = color;
            }
            pixels[index++] = value >> 8;
            pixels[index++] = (uint8_t)value;
        }
        // 矩形宽度不一定是 BLOCK_WIDTH 的整数倍，最后一批也要发送。
        if ((col + 1U) % BLOCK_WIDTH == 0 || col + 1U == width) {
            if (!sendPixels(index)) return false;
            index = 0;
        }
    }
    return true;
}

bool LCD_DrawCenteredLine(uint16_t y, const char *text, uint8_t scale, uint16_t color)
{
    const uint16_t width = 240;
    return LCD_DrawTextBox((LCD_WIDTH - width) / 2U, y, width, FONT_HEIGHT * scale,
                           text, scale, color, 0);
}
