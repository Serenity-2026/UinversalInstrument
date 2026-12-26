#include "WaveformDisplay.h"
#include <string.h>

// 将一段波形合并到当前列。先判断整段是否超出网格，再裁剪穿过边界的部分。
static void vAddWaveformSegment(WaveformColumn *column, int y1, int y2)
{
    int top = y1 < y2 ? y1 : y2;
    int bottom = y1 > y2 ? y1 : y2;
    if (bottom < 0 || top > GRID_HEIGHT) {
        return;
    }
    if (top < 0) {
        top = 0;
    }
    if (bottom > GRID_HEIGHT) {
        bottom = GRID_HEIGHT;
    }

    // 多个采样点落在同一列时保留峰值，避免只取第一个点而漏掉窄脉冲。
    if (!column->visible || top < column->top) {
        column->top = top;
    }
    if (!column->visible || bottom > column->bottom) {
        column->bottom = bottom;
    }
    column->visible = true;
}

void vBuildWaveformColumns(const uint16_t samples[WAVEFORM_SAMPLE_COUNT], float vdda, float sampleRate,
                           ScaleSettings scale, WaveformColumn columns[GRID_WIDTH + 1])
{
    // 单次保持后再扩大时间窗口，原始数据没有覆盖的列保持空白。
    memset(columns, 0, (GRID_WIDTH + 1) * sizeof(WaveformColumn));

    // 每格点数 = 这一帧实际的采样率 × 当前每格秒数。换档后旧帧仍按原来的采样间隔绘制。
    const float samplesPerDiv = sampleRate * scale.secondsPerDiv;
    const float pixelsPerSample = X_PIXELS_PER_DIV / samplesPerDiv;
    const float pixelsPerVolt = Y_PIXELS_PER_DIV / scale.voltsPerDiv;
    const float voltsPerCount = vdda / 4095.0f;
    int lastX = 0;
    int lastY = 0;

    for (uint32_t i = 0; i < WAVEFORM_SAMPLE_COUNT; ++i) {
        const int x = (int)(i * pixelsPerSample + 0.5f);

        // PA1 和比较器正端接同一信号。按 1 倍档还原电压，与 PA0 触发线使用相同的零点。
        const float vPa1 = samples[i] * voltsPerCount;
        const float voltage = vPa1 * 2.0f - 2.5f;
        const float offset = voltage * pixelsPerVolt;
        // 屏幕向下为正，所以正电压要从零电压线向上减去像素数。
        const int y = ZERO_Y - (int)(offset >= 0 ? offset + 0.5f : offset - 0.5f);

        if (x == lastX) {
            vAddWaveformSegment(&columns[x], i == 0 ? y : lastY, y);
        } else {
            // 时间轴放大时，相邻采样点之间可能隔着多列。按两点之间的直线逐列补齐。
            int previousY = lastY;
            for (int column = lastX + 1; column <= x && column <= GRID_WIDTH; ++column) {
                int nextY = y;
                if (column < x) {
                    nextY = lastY + (int64_t)(y - lastY) * (column - lastX) / (x - lastX);
                }
                vAddWaveformSegment(&columns[column], previousY, nextY);
                previousY = nextY;
            }
        }
        if (x > GRID_WIDTH) {
            break;
        }
        lastX = x;
        lastY = y;
    }
}
