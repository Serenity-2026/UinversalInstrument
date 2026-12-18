#include "LCDTask.h"
#include "Dmm.h"
#include "LCD.h"
#include "task.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// 下标与 Dmm.c 中 cGetDMMRange() 的返回值一致，限值单位为 V 或 Ω。
static const struct {
    const char *label;
    float limit;
} ranges[] = {
    {"RANGE  50 V", 50}, {"RANGE  10 V", 10}, {"RANGE  2 V", 2},
    {"RANGE  1 k" LCD_OHM, 1000}, {"RANGE  10 k" LCD_OHM, 10000},
    {"RANGE  100 k" LCD_OHM, 100000}, {"RANGE  1 M" LCD_OHM, 1000000}
};

static void formatReading(char *out, size_t capacity, DmmData data)
{
    const bool voltage = data.range <= 2;
    const float magnitude = fabsf(data.result);
    if (!isfinite(data.result) || magnitude > ranges[data.range].limit ||
        (!voltage && data.result < 0)) {
        sniprintf(out, capacity, "OL");
        return;
    }

    const char *unit = "V";
    float value = magnitude;
    int decimals = data.range == 0 ? 2 : 3;
    if (!voltage) {
        if (magnitude >= 999950.0f) {
            value /= 1000000.0f;
            unit = "M" LCD_OHM;
        } else if (magnitude >= 999.95f) {
            value /= 1000.0f;
            unit = "k" LCD_OHM;
        } else {
            unit = LCD_OHM;
        }
        decimals = value < 10 ? 3 : (value < 100 ? 2 : 1);
    }

    // 只用整数格式化，避免在另一个任务里同时调用浮点 printf。
    const unsigned long factor = decimals == 3 ? 1000 : (decimals == 2 ? 100 : 10);
    const unsigned long rounded = (unsigned long)(value * factor + 0.5f);
    const char *sign = data.result < 0 && rounded != 0 ? "-" : "";
    sniprintf(out, capacity, "%s%lu.%0*lu %s", sign, rounded / factor,
              decimals, rounded % factor, unit);
}

void vLCDTask(void *pvParameters)
{
    (void)pvParameters;
    for (;;) {
        if (!LCD_Init()) {
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }

        const char *lastRange = NULL;
        char previous[16] = {0};
        for (;;) {
            // 同一份快照提供档位和读数，peek 不会取走串口任务的数据。
            DmmData data = xGetDmmData();
            const char *label = "RANGE  --";
            char reading[16] = "--";
            if (data.range < sizeof(ranges) / sizeof(ranges[0])) {
                label = ranges[data.range].label;
                formatReading(reading, sizeof(reading), data);
            }
            if (label != lastRange &&
                !LCD_DrawCenteredLine(LCD_HEIGHT - 58, label, 2, LCD_CYAN)) {
                break;
            }
            lastRange = label;
            if (strcmp(previous, reading) != 0) {
                if (!LCD_DrawCenteredLine(LCD_HEIGHT - 36, reading, 4, LCD_WHITE)) {
                    break;
                }
                memcpy(previous, reading, sizeof(previous));
            }
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        // SPI 传输失败时延迟重试，重新初始化后两行都重绘。
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
