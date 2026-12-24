#include "LCD.h"
#include "main.h"
#include "task.h"
#include "semphr.h"
#include <string.h>

extern SPI_HandleTypeDef hspi1;
// 这个二值信号量告诉任务“上一批像素已发完”，与选择刷新区域的事件组用途不同。
static SemaphoreHandle_t dmaDone;

// 每批最多 60 列、高 28 像素。复用这块缓冲区清屏、刷新文字。
#define BLOCK_WIDTH 60U
#define MAX_SCALE 4U
#define FONT_HEIGHT 7U
#define MAX_BOX_HEIGHT (FONT_HEIGHT * MAX_SCALE)
static uint8_t pixels[BLOCK_WIDTH * MAX_BOX_HEIGHT * 2U];

/**
 * @brief 一批像素发送完成后，HAL 在中断中回调此函数，唤醒等待中的 LCD 任务。
 * @param[in] hspi 完成本次发送的 SPI 句柄地址。只处理 LCD 使用的 SPI1。
 * @return 无返回值。通过 dmaDone 信号量通知 sendPixels 可以继续执行。
 */
void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
    if (hspi == &hspi1 && dmaDone != NULL) {
        BaseType_t woken = pdFALSE;
        xSemaphoreGiveFromISR(dmaDone, &woken);
        portYIELD_FROM_ISR(woken);
    }
}

/**
 * @brief 用阻塞式 SPI 发送一条屏幕命令，随后发送它的参数。
 * @param[in] cmd 单字节命令，例如 0x2C 表示准备写入像素。
 * @param[in] args 参数数组的首地址。命令没有参数时传 NULL。
 * @param[in] count 参数字节数，不含 cmd。传 0 时只发送命令。
 * @return true 表示命令及参数都发送成功，false 表示 SPI 发送失败或超时。
 */
static bool sendCommand(uint8_t cmd, const uint8_t *args, uint16_t count)
{
    // RS 拉低表示发送命令，NSS 拉低选中屏幕。有参数时再拉高 RS 发送数据。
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

/**
 * @brief 把 pixels 数组中准备好的一批像素通过 SPI1 的 DMA 发送给屏幕。
 * @param[in] bytes 从数组开头发送的字节数，不能超过 sizeof(pixels)。
 *                  RGB565 每个像素占 2 字节，例如 60 列 × 16 行需要 1920 字节。
 * @return true 表示收到本批 DMA 完成信号。启动失败或等待超时则返回 false。
 * @note DMA 搬运数据时，LCD 任务阻塞等待最多 100 ms，其他任务仍可运行。
 */
static bool sendPixels(uint16_t bytes)
{
    HAL_GPIO_WritePin(LCD_RS_GPIO_Port, LCD_RS_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin, GPIO_PIN_RESET);
    // 启动成功后才等待回调释放信号量，防止下一批像素提前覆盖 pixels。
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

/**
 * @brief 给屏幕设置要写入的行或列范围，每个坐标都先发送高字节。
 * @param[in] cmd 0x2A 设置列范围，0x2B 设置行范围。
 * @param[in] start 控制器坐标中的起始位置，包含该位置。
 * @param[in] end 控制器坐标中的结束位置，也包含该位置。
 * @return true 表示范围命令发送成功，false 表示发送失败。
 */
static bool setRange(uint8_t cmd, uint16_t start, uint16_t end)
{
    const uint8_t args[] = {start >> 8, start & 0xFF, end >> 8, end & 0xFF};
    return sendCommand(cmd, args, sizeof(args));
}

/**
 * @brief 选中即将刷新的矩形，发送写入命令。实际像素随后由 sendPixels 发送。
 * @param[in] x 矩形左上角的横屏 x 坐标，单位为像素。
 * @param[in] y 矩形左上角的横屏 y 坐标，单位为像素。
 * @param[in] w 矩形宽度，单位为像素。
 * @param[in] h 矩形高度，单位为像素。
 * @return true 表示屏幕已准备接收像素，false 表示有命令发送失败。
 */
static bool startWrite(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    // 板上 ST7789 使用默认扫描方向。横屏 x 对应行，y 对应反向的列。
    // 结束位置也在范围内，所以宽度为 w 时，最后一个坐标为 x + w - 1。
    return setRange(0x2B, x, x + w - 1) &&
           setRange(0x2A, LCD_HEIGHT - y - h, LCD_HEIGHT - 1 - y) &&
           sendCommand(0x2C, NULL, 0);
}

/**
 * @brief 复位并唤醒屏幕，设置 RGB565 格式，清屏后打开背光。无输入参数。
 * @return true 表示初始化完成。创建信号量、发送命令或清屏失败时返回 false。
 * @note 由 vLCDTask 调用。函数内部有延时和信号量等待，不能在中断中调用。
 */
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

    // 先把缓冲区填成黑色，再分批发送整屏的 320 × 240 × 2 字节。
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

/**
 * @brief 将一行或一列颜色转换为屏幕扫描顺序并发送。
 * @param[in] x 左端或顶端的横坐标，单位为像素。
 * @param[in] y 左端或顶端的纵坐标，单位为像素。
 * @param[in] colors 按从左到右或从上到下排列的 RGB565 颜色数组。
 * @param[in] length 像素个数。
 * @param[in] vertical true 表示竖线，false 表示横线。
 * @return 所有像素发送完成返回 true，参数或传输出错返回 false。
 */
bool LCD_DrawPixelLine(uint16_t x, uint16_t y, const uint16_t *colors,
                       uint16_t length, bool vertical)
{
    const uint16_t width = vertical ? 1U : length;
    const uint16_t height = vertical ? length : 1U;
    if (colors == NULL || length == 0 || length * 2U > sizeof(pixels) ||
        x + width > LCD_WIDTH || y + height > LCD_HEIGHT) {
        return false;
    }

    const bool ready = startWrite(x, y, width, height);
    if (!ready) {
        return false;
    }
    // 横屏时屏幕逐列从下向上接收像素，竖线需要倒序发送。
    for (unsigned i = 0; i < length; ++i) {
        const unsigned index = vertical ? length - 1U - i : i;
        const uint16_t color = colors[index];
        pixels[2U * i] = color >> 8;
        pixels[2U * i + 1U] = (uint8_t)color;
    }
    return sendPixels(length * 2U);
}

/**
 * @brief 从内置 5 × 7 点阵字库中查找一个字符。
 * @param[in] c 单字节字符，例如 'V' 或 '5'。
 * @return 指向 5 个只读字节的指针，每个字节代表一列，最低位在上。
 *         字库没有该字符时返回 NULL，调用者无需释放内存。
 */
static const uint8_t *glyph(char c)
{
    static const char alphabet[] = "0123456789.- RANGEVMkOL" LCD_OHM "PWDwr:"
                                   "enatoFSiquTglHzdhcxymsC+";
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
        {0x38,0x54,0x54,0x54,0x18}, {0x7C,0x08,0x04,0x04,0x78}, // e n
        {0x20,0x54,0x54,0x54,0x78}, {0x04,0x3F,0x44,0x40,0x20}, // a t
        {0x38,0x44,0x44,0x44,0x38}, {0x7F,0x09,0x09,0x09,0x01}, // o F
        {0x46,0x49,0x49,0x49,0x31}, {0x00,0x44,0x7D,0x40,0x00}, // S i
        {0x0C,0x12,0x12,0x14,0x7E}, {0x3C,0x40,0x40,0x20,0x7C}, // q u
        {0x01,0x01,0x7F,0x01,0x01}, {0x0C,0x52,0x52,0x52,0x3E}, // T g
        {0x00,0x41,0x7F,0x40,0x00}, {0x7F,0x08,0x08,0x08,0x7F}, // l H
        {0x44,0x64,0x54,0x4C,0x44},                              // z
        {0x38,0x44,0x44,0x48,0x7F}, {0x7F,0x08,0x04,0x04,0x78}, // d h
        {0x38,0x44,0x44,0x44,0x20}, {0x44,0x28,0x10,0x28,0x44}, // c x
        {0x0C,0x50,0x50,0x50,0x3C}, {0x7C,0x04,0x18,0x04,0x78}, // y m
        {0x48,0x54,0x54,0x54,0x20}, {0x3E,0x41,0x41,0x41,0x22}, // s C
        {0x08,0x08,0x3E,0x08,0x08},                              // +
    };
    _Static_assert(sizeof(alphabet) - 1 == sizeof(font) / sizeof(font[0]), "font");
    const char *p = strchr(alphabet, c);
    return p ? font[p - alphabet] : NULL;
}

/**
 * @brief 计算字符在放大前占用的列数，用于文字居中和排版。
 * @param[in] c 要计算宽度的单字节字符。
 * @return 点号和冒号为 1 列，空格为 3 列，其余为 5 列，不含字符间距。
 */
static unsigned glyphWidth(char c)
{
    if (c == '.' || c == ':') return 1;
    if (c == ' ') return 3;
    return 5;
}

/**
 * @brief 把字符串转换成像素，在矩形内居中绘制，同时清除矩形内的旧文字。
 * @param[in] x 矩形左边的横坐标，单位为像素，0 在最左侧。
 * @param[in] y 矩形顶边的纵坐标，单位为像素，0 在最上方。
 * @param[in] width 矩形宽度，单位为像素，必须能放下完整字符串。
 * @param[in] height 矩形高度，单位为像素，范围为 7 × scale 至 28。
 * @param[in] text 要绘制的字符串，例如 "Pwr:10.34V"。
 * @param[in] scale 字体放大倍数，取 1 至 4。例如 2 表示字高 14 像素。
 * @param[in] color 文字的 RGB565 颜色，例如 LCD_NAVY。
 * @param[in] background 空白区域的 RGB565 颜色，例如 LCD_LIGHT_BLUE。
 * @return true 表示整个矩形已发送完毕。越界、文字放不下、缺字或发送失败时返回 false。
 */
bool LCD_DrawTextBox(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                     const char *text, uint8_t scale, uint16_t color, uint16_t background)
{
    const unsigned textHeight = FONT_HEIGHT * scale;
    if (!text || !scale || !width || height < textHeight || height > MAX_BOX_HEIGHT ||
        x + width > LCD_WIDTH || y + height > LCD_HEIGHT) {
        return false;
    }
    // 第一步，计算整行文字实际占用的宽度，包含相邻字符间的空隙。
    uint8_t columns[LCD_WIDTH] = {0};
    const unsigned gap = scale == 1 ? 2 : scale;
    unsigned textWidth = 0;
    for (const char *p = text; *p; ++p) {
        if (p != text) textWidth += gap;
        textWidth += glyphWidth(*p) * scale;
        if (textWidth > width) return false;
    }
    // 第二步，将多余空间平分到两侧。columns 保存每一列的点阵，暂时没有颜色。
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

    // 第三步，只选中目标矩形，按屏幕扫描顺序逐列从下到上填入颜色。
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
            // 一个 RGB565 像素拆成两个字节，先放高字节，再放低字节。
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

/**
 * @brief 用 LCD_DrawTextBox 在屏幕水平中央绘制一行 240 像素宽的黑底文字。
 * @param[in] y 文字顶边的纵坐标，单位为像素。
 * @param[in] text 要显示的字符串。
 * @param[in] scale 字体放大倍数，取 1 至 4。
 * @param[in] color RGB565 文字颜色。
 * @return 直接返回 LCD_DrawTextBox 的结果，true 表示成功，false 表示失败。
 */
bool LCD_DrawCenteredLine(uint16_t y, const char *text, uint8_t scale, uint16_t color)
{
    const uint16_t width = 240;
    return LCD_DrawTextBox((LCD_WIDTH - width) / 2U, y, width, FONT_HEIGHT * scale,
                           text, scale, color, 0);
}
