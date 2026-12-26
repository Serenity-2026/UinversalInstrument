#ifndef WAVEFORM_DISPLAY_H
#define WAVEFORM_DISPLAY_H

#include "ScalePanel.h"
#include "WaveformCapture.h"

// 网格和波形共用同一套坐标。左上角为 (0, 0)，向右为时间增加，向下为电压降低。
enum {
    X_PIXELS_PER_DIV = 28, Y_PIXELS_PER_DIV = 25,
    GRID_WIDTH = SCALE_TIME_DIVS * X_PIXELS_PER_DIV,
    GRID_HEIGHT = 6 * Y_PIXELS_PER_DIV,
    ZERO_Y = GRID_HEIGHT / 2
};

// 同一列可能有多个采样点，记录这列波形的上、下端点，包含两个端点。
typedef struct {
    bool visible;
    uint8_t top;
    uint8_t bottom;
} WaveformColumn;

void vBuildWaveformColumns(const uint16_t samples[WAVEFORM_SAMPLE_COUNT], float vdda, float sampleRate,
                           ScaleSettings scale, WaveformColumn columns[GRID_WIDTH + 1]);

#endif
