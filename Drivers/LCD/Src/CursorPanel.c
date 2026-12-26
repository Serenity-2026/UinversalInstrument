#include "CursorPanel.h"
#include "LCD.h"
#include "ScalePanel.h"
#include "WaveformDisplay.h"
#include "FreeRTOS.h"
#include "task.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// 8 × 6 格。时间从左边界起算，电压从水平中线起算，向上为正。
enum {
    GRID_LEFT = 8, GRID_TOP = 50,
    TRIG_ABOVE = ZERO_Y + 1, TRIG_BELOW = -ZERO_Y - 1,
    TRIG_NONE = ZERO_Y + 2
};

#define GRID_COLOR     0x2945U
#define ZERO_COLOR     0x52AAU
#define PAIR_1_COLOR   LCD_PANEL_CURSOR
#define PAIR_2_COLOR   LCD_PANEL_PINK

typedef enum {
    CURSOR_NONE = -1,
    CURSOR_X1 = 0, CURSOR_X2, CURSOR_Y1, CURSOR_Y2,
    CURSOR_COUNT
} CursorId;

typedef struct {
    CursorId selected;
    int position[CURSOR_COUNT];  // 单位为像素，x 相对左边界，y 相对零电压线
    int trigger; // LCD 任务计算的像素偏移量，正值向上。超出网格用 TRIG_* 标记。
} CursorState;

static float triggerVolts = NAN;
// 只由 LCD 任务更新。移动游标时也要知道当前波形在哪些像素上。
static CursorState displayed;
static WaveformColumn waveform[GRID_WIDTH + 1];

void vCursorPanelSetTriggerVoltage(float volts)
{
    triggerVolts = volts;
}

static int triggerOffset(unsigned mvPerDiv)
{
    if (!isfinite(triggerVolts) || mvPerDiv == 0) {
        return TRIG_NONE;
    }
    // 每格 25 像素。用整数微伏取整，避免 2.34 V 等半像素位置的浮点舍入误差。
    const unsigned uvPerPixel = mvPerDiv * 1000U / Y_PIXELS_PER_DIV;
    const float magnitudeUv = fabsf(triggerVolts) * 1000000.0f;
    if (magnitudeUv > ZERO_Y * uvPerPixel + 0.5f) {
        return triggerVolts > 0 ? TRIG_ABOVE : TRIG_BELOW;
    }
    const unsigned uv = (unsigned)(magnitudeUv + 0.5f);
    const int offset = (uv + uvPerPixel / 2U) / uvPerPixel;
    return triggerVolts < 0 ? -offset : offset;
}

// 超量程时只在网格左侧画方向箭头，不把实际电平误画在边界上。
static bool drawTriggerArrow(int position, bool visible)
{
    const bool above = position == TRIG_ABOVE;
    const int top = above ? GRID_TOP : GRID_TOP + GRID_HEIGHT - 6;
    for (int row = 0; row < 7; ++row) {
        uint16_t pixels[7] = {0};
        if (visible) {
            const int depth = above ? row : 6 - row;
            pixels[3] = LCD_CYAN;
            if (depth <= 3) {
                pixels[3 - depth] = pixels[3 + depth] = LCD_CYAN;
            }
        }
        if (!LCD_DrawPixelLine(0, top + row, pixels, 7, false)) return false;
    }
    return true;
}

// 只有按键任务写入。初始时间位置为 2.5 和 4.5 格，电压位置为 +2 和 -2 格。
static CursorState cursors = {
    .selected = CURSOR_NONE,
    .position = {
        [CURSOR_X1] = 5 * X_PIXELS_PER_DIV / 2,
        [CURSOR_X2] = 9 * X_PIXELS_PER_DIV / 2,
        [CURSOR_Y1] = 2 * Y_PIXELS_PER_DIV,
        [CURSOR_Y2] = -2 * Y_PIXELS_PER_DIV
    }
};

/**
 * @brief 按 KEY3 循环选中 x1、x2、y1、y2。无输入参数。
 * @return 每次按下都会改变高亮位置，返回 true。
 */
bool CursorPanel_Select(void)
{
    cursors.selected = (cursors.selected + 1) % CURSOR_COUNT;
    return true;
}

/**
 * @brief 离开面板时仅取消高亮，不复位游标。无输入参数。
 * @return 有选中项时返回 true，否则返回 false。
 */
bool CursorPanel_Deselect(void)
{
    if (cursors.selected == CURSOR_NONE) {
        return false;
    }
    cursors.selected = CURSOR_NONE;
    return true;
}

/**
 * @brief 根据选中的轴限制移动范围。游标停在网格边缘，不回绕。
 * @param[in] direction 上键为 +1，下键为 -1，每次移动一个像素。
 * @return 位置改变返回 true，无效操作返回 false。
 */
bool CursorPanel_Adjust(int direction)
{
    const CursorId id = cursors.selected;
    if (id == CURSOR_NONE || (direction != 1 && direction != -1)) {
        return false;
    }

    const int next = cursors.position[id] + direction;
    if (id == CURSOR_X1 || id == CURSOR_X2) {
        if (next < 0 || next > GRID_WIDTH) {
            return false;
        }
    } else if (next < -ZERO_Y || next > ZERO_Y) {
        return false;
    }
    cursors.position[id] = next;
    return true;
}

/**
 * @brief 按两行两列绘制选择框。普通切换只更新原来和现在选中的格子。
 * @param[in] previous 上次高亮的游标，CURSOR_NONE 表示没有高亮。
 * @param[in] selected 本次要高亮的游标。
 * @param[in] fullRefresh 为 true 时同时绘制标题和灰底。
 * @return 所有绘制成功返回 true，传输失败返回 false。
 */
static bool drawCursorMenu(CursorId previous, CursorId selected, bool fullRefresh)
{
    static const char *const names[] = {"x1", "x2", "y1", "y2"};
    const unsigned top = LCD_PANEL_TOP(CURSOR_PANEL_NUMBER);
    const unsigned bodyY = top + LCD_PANEL_TITLE_H;
    const unsigned columnWidth = LCD_PANEL_WIDTH / 2U;
    bool ok;

    if (fullRefresh) {
        ok = LCD_DrawTextBox(LCD_PANEL_X, top, LCD_PANEL_WIDTH, LCD_PANEL_TITLE_H,
                             "Cursor", 1, LCD_PANEL_INK, LCD_PANEL_PINK);
        if (!ok) {
            return false;
        }
        for (unsigned row = 0; row < 2; ++row) {
            const unsigned y = bodyY + row * LCD_PANEL_ROW_H;
            ok = LCD_DrawTextBox(LCD_PANEL_X, y, LCD_PANEL_WIDTH, LCD_PANEL_ROW_H,
                                 "", 1, LCD_PANEL_INK, LCD_PANEL_GRAY);
            if (!ok) {
                return false;
            }
        }
    }

    for (int id = 0; id < CURSOR_COUNT; ++id) {
        if (!fullRefresh && id != previous && id != selected) {
            continue;
        }
        const unsigned x = LCD_PANEL_X + (id % 2) * columnWidth + 6U;
        const unsigned y = bodyY + (id / 2) * LCD_PANEL_ROW_H + 2U;
        const uint16_t background = id == selected ? LCD_PANEL_CURSOR : LCD_PANEL_GRAY;
        ok = LCD_DrawTextBox(x, y, columnWidth - 12U, LCD_PANEL_ROW_H - 4U,
                             names[id], 1, LCD_PANEL_INK, background);
        if (!ok) {
            return false;
        }
    }
    return true;
}

/**
 * @brief 重算一行或一列中的指定区间，擦除旧波形时也能恢复网格和游标。
 * @param[in] state 本次绘制使用的四条线的位置。
 * @param[in] vertical true 画竖线，false 画横线。
 * @param[in] position 竖线距左边界的像素数，或横线相对零电压线向上的像素数。
 * @param[in] start 起始像素在该行或列中的位置。
 * @param[in] length 本次重画的像素个数。
 * @return 本行或本列发送成功返回 true，否则返回 false。
 */
static bool bDrawGridSegment(const CursorState *state, bool vertical, int position,
                             int start, int length)
{
    // 只缓存一条线，避免占用整屏显存或任务栈。边界两端均包含在内。
    static uint16_t colors[GRID_WIDTH + 1];
    const int startX = vertical ? position : start;
    const int startY = vertical ? start : ZERO_Y - position;

    for (int i = 0; i < length; ++i) {
        const int x = vertical ? startX : startX + i;
        const int y = vertical ? startY + i : startY;
        const bool first = x == state->position[CURSOR_X1] || y == ZERO_Y - state->position[CURSOR_Y1];
        const bool second = x == state->position[CURSOR_X2] || y == ZERO_Y - state->position[CURSOR_Y2];

        // 游标、触发线、波形共用这一套绘制顺序，局部刷新也不会擦掉其他线。
        if (waveform[x].visible && y >= waveform[x].top && y <= waveform[x].bottom) {
            colors[i] = LCD_AMBER;
        } else if (y == ZERO_Y - state->trigger && x % 8 < 5) {
            colors[i] = LCD_CYAN;
        } else if (first && second) {
            // 两线重合时交替显示两种颜色，仍能看出有两条线。
            colors[i] = (x + y) % 2 == 0 ? PAIR_1_COLOR : PAIR_2_COLOR;
        } else if (first) {
            colors[i] = PAIR_1_COLOR;
        } else if (second) {
            colors[i] = PAIR_2_COLOR;
        } else if (y == ZERO_Y) {
            colors[i] = ZERO_COLOR;
        } else if (x % X_PIXELS_PER_DIV == 0 || y % Y_PIXELS_PER_DIV == 0) {
            colors[i] = GRID_COLOR;
        } else {
            colors[i] = 0;  // 黑底
        }
    }
    return LCD_DrawPixelLine(GRID_LEFT + startX, GRID_TOP + startY, colors, length, vertical);
}

static bool drawGridLine(const CursorState *state, bool vertical, int position)
{
    const int length = vertical ? GRID_HEIGHT + 1 : GRID_WIDTH + 1;
    return bDrawGridSegment(state, vertical, position, 0, length);
}

bool bCursorPanelDrawWaveform(const uint16_t *samples, float vdda, float sampleRate)
{
    static WaveformColumn next[GRID_WIDTH + 1];
    vBuildWaveformColumns(samples, vdda, sampleRate, ScalePanel_GetSettings(), next);

    for (int x = 0; x <= GRID_WIDTH; ++x) {
        const WaveformColumn old = waveform[x];
        const WaveformColumn current = next[x];
        if (old.visible == current.visible && old.top == current.top && old.bottom == current.bottom) {
            continue;
        }

        // 只重画新旧波形覆盖的区间。新波形超出屏幕时，也要把旧波形擦干净。
        int top = current.top;
        int bottom = current.bottom;
        if (old.visible && (!current.visible || old.top < top)) {
            top = old.top;
        }
        if (old.visible && (!current.visible || old.bottom > bottom)) {
            bottom = old.bottom;
        }
        waveform[x] = current;
        if (!bDrawGridSegment(&displayed, true, x, top, bottom - top + 1)) {
            return false;
        }
    }
    return true;
}

/**
 * @brief 清屏后绘制网格。移动时只重画旧位置和新位置，不清整块区域。
 * @param[in] previous 上次成功显示的游标位置。
 * @param[in] current 本次要显示的游标位置。
 * @param[in] fullRefresh 首次启动或屏幕恢复时为 true。
 * @return 绘制成功返回 true，传输失败返回 false。
 */
static bool drawCursorLines(const CursorState *previous, const CursorState *current, bool fullRefresh)
{
    bool ok;
    if (fullRefresh) {
        for (int x = 0; x <= GRID_WIDTH; x += X_PIXELS_PER_DIV) {
            ok = drawGridLine(current, true, x);
            if (!ok) {
                return false;
            }
        }
        for (int y = -ZERO_Y; y <= ZERO_Y; y += Y_PIXELS_PER_DIV) {
            ok = drawGridLine(current, false, y);
            if (!ok) {
                return false;
            }
        }
    }

    if (fullRefresh || current->trigger != previous->trigger) {
        // 用新状态重算旧行，恢复被虚线覆盖的像素。
        if (!fullRefresh && previous->trigger != TRIG_NONE) {
            const int old = previous->trigger;
            ok = (old == TRIG_ABOVE || old == TRIG_BELOW)
                ? drawTriggerArrow(old, false) : drawGridLine(current, false, old);
            if (!ok) return false;
        }
        if (current->trigger != TRIG_NONE) {
            const int next = current->trigger;
            ok = (next == TRIG_ABOVE || next == TRIG_BELOW)
                ? drawTriggerArrow(next, true) : drawGridLine(current, false, next);
            if (!ok) return false;
        }
    }

    for (int id = 0; id < CURSOR_COUNT; ++id) {
        const bool vertical = id == CURSOR_X1 || id == CURSOR_X2;
        if (!fullRefresh) {
            if (current->position[id] == previous->position[id]) {
                continue;
            }
            ok = drawGridLine(current, vertical, previous->position[id]);
            if (!ok) {
                return false;
            }
        }
        ok = drawGridLine(current, vertical, current->position[id]);
        if (!ok) {
            return false;
        }
    }
    return true;
}

/**
 * @brief 把像素距离换算成时间或电压。毫伏显示两位小数，其他单位显示三位小数。
 * @param[out] text 接收完整读数的字符串缓冲区。
 * @param[in] size 缓冲区字节数，包含结尾的空字符。
 * @param[in] prefix 游标名称和冒号，差值行传空字符串。
 * @param[in] offset 有符号的像素距离，差值行传第二条线位置减第一条线位置。
 * @param[in] timeAxis true 表示时间，false 表示电压。
 * @param[in] perDiv 每格的微秒数或毫伏数。
 * @return 无返回值，结果写入 text。
 */
static void formatCursorValue(char *text, size_t size, const char *prefix, int offset,
                              bool timeAxis, unsigned perDiv)
{
    // 读数 = 像素距离 × 每格数值 / 每格像素数。先乘后除，保留不足一格的部分。
    const unsigned pixelsPerDiv = timeAxis ? X_PIXELS_PER_DIV : Y_PIXELS_PER_DIV;
    const unsigned distance = offset < 0 ? -offset : offset;
    const unsigned numerator = distance * perDiv;
    const char *sign = offset < 0 ? "-" : "";

    // 纵向每格 25 像素，最小档每像素 0.04 mV。两位小数可精确显示并给负号留出空间。
    if (!timeAxis && numerator < 1000U * pixelsPerDiv) {
        const unsigned hundredths = (numerator * 100U + pixelsPerDiv / 2U) / pixelsPerDiv;
        sniprintf(text, size, "%s%s%u.%02umV", prefix, sign,
                  hundredths / 100U, hundredths % 100U);
        return;
    }

    const char *unit;
    unsigned thousandths;

    // 先选单位，再将读数取整到该单位的千分之一，避免使用浮点 printf。
    if (timeAxis && numerator >= 1000000U * pixelsPerDiv) {
        unit = "s";
        const unsigned divisor = 1000U * pixelsPerDiv;
        thousandths = (numerator + divisor / 2U) / divisor;
    } else if (numerator >= 1000U * pixelsPerDiv) {
        unit = timeAxis ? "ms" : "V";
        thousandths = (numerator + pixelsPerDiv / 2U) / pixelsPerDiv;
    } else {
        unit = "us";
        thousandths = (numerator * 1000U + pixelsPerDiv / 2U) / pixelsPerDiv;
    }

    sniprintf(text, size, "%s%s%u.%03u%s", prefix, sign,
              thousandths / 1000U, thousandths % 1000U, unit);
}

/**
 * @brief 分别更新左上角的时间列和电压列。第三行始终显示第二条线减第一条线。
 * @param[in] previous 上一次显示的游标状态。
 * @param[in] current 本次要显示的游标状态。
 * @param[in] timeAxis true 更新左列时间，false 更新右列电压。
 * @param[in] perDiv 时间列传每格微秒数，电压列传每格毫伏数。
 * @param[in] redrawColumn 清屏或对应轴的缩放比变化时为 true，需要重画整列。
 * @return 成功返回 true，任一读数绘制失败返回 false。
 */
static bool drawCursorColumn(const CursorState *previous, const CursorState *current,
                             bool timeAxis, unsigned perDiv, bool redrawColumn)
{
    const int first = timeAxis ? CURSOR_X1 : CURSOR_Y1;
    const int second = timeAxis ? CURSOR_X2 : CURSOR_Y2;
    const bool firstChanged = current->position[first] != previous->position[first];
    const bool secondChanged = current->position[second] != previous->position[second];
    if (!redrawColumn && !firstChanged && !secondChanged) {
        return true;
    }

    // 左上角两列共 164 像素，右侧给黄色 Scale 标签留出间距。
    const unsigned width = 82U;
    const unsigned x = timeAxis ? 6U : 6U + width;
    static const char *const prefixes[] = {"x1:", "x2:", "y1:", "y2:"};
    static const uint16_t backgrounds[] = {PAIR_1_COLOR, PAIR_2_COLOR, 0};
    const int a = current->position[first];
    const int b = current->position[second];
    const int offsets[] = {a, b, b - a};

    for (int row = 0; row < 3; ++row) {
        if (!redrawColumn && ((row == 0 && !firstChanged) || (row == 1 && !secondChanged))) {
            continue;
        }
        const char *prefix = row == 2 ? "" : prefixes[first + row];
        char text[20];
        formatCursorValue(text, sizeof(text), prefix, offsets[row], timeAxis, perDiv);
        const uint16_t ink = row == 2 ? LCD_WHITE : LCD_PANEL_INK;
        const bool ok = LCD_DrawTextBox(x, 6U + row * 15U, width, 11U,
                                        text, 1, ink, backgrounds[row]);
        if (!ok) {
            return false;
        }
    }
    return true;
}

/**
 * @brief 读取当前游标和缩放设置，分别更新选择框、网格线和标签。
 * @param[in] fullRefresh 屏幕刚清空时传 true，按键触发时传 false。
 * @return 成功返回 true，失败返回 false，由 LCD 任务重新初始化屏幕。
 */
bool CursorPanel_Draw(bool fullRefresh)
{
    // displayed 只由 LCD 任务使用。按键任务即使在 DMA 传输期间修改位置，也不会丢失移动量。
    static unsigned lastUsPerDiv;
    static unsigned lastMvPerDiv;

    if (fullRefresh) {
        // 屏幕重新初始化后，即使新帧和旧帧相同，也要把曲线重新画出来。
        memset(waveform, 0, sizeof(waveform));
    }

    taskENTER_CRITICAL();
    CursorState current = cursors;
    taskEXIT_CRITICAL();

    // Scale 表中所有档位都是整数微秒和整数毫伏，先还原为整数再计算游标读数。
    const ScaleSettings settings = ScalePanel_GetSettings();
    const unsigned usPerDiv = (unsigned)(settings.secondsPerDiv * 1000000.0f + 0.5f);
    const unsigned mvPerDiv = (unsigned)(settings.voltsPerDiv * 1000.0f + 0.5f);
    current.trigger = triggerOffset(mvPerDiv);
    bool ok;
    if (fullRefresh || displayed.selected != current.selected) {
        ok = drawCursorMenu(displayed.selected, current.selected, fullRefresh);
        if (!ok) {
            return false;
        }
    }
    ok = drawCursorLines(&displayed, &current, fullRefresh);
    if (!ok) {
        return false;
    }
    ok = drawCursorColumn(&displayed, &current, true, usPerDiv,
                          fullRefresh || usPerDiv != lastUsPerDiv);
    if (!ok) {
        return false;
    }
    ok = drawCursorColumn(&displayed, &current, false, mvPerDiv,
                          fullRefresh || mvPerDiv != lastMvPerDiv);
    if (!ok) {
        return false;
    }
    displayed = current;
    lastUsPerDiv = usPerDiv;
    lastMvPerDiv = mvPerDiv;
    return true;
}
