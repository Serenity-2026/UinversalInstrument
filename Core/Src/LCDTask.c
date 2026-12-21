#include "LCDTask.h"
#include "Dmm.h"
#include "LCD.h"
#include "task.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define STATUS_Y      (LCD_HEIGHT - 32U)
#define STATUS_HEIGHT 16U
#define POWER_X       12U
#define POWER_WIDTH   88U
#define DMM_X         (POWER_X + POWER_WIDTH + 12U)
#define DMM_WIDTH     116U

// 下标与 Dmm.c 中 cGetDMMRange() 的返回值一致，限值单位为 V 或 Ω。
static const struct {
    const char *label;
    float limit;
} ranges[] = {
    {"50V", 50}, {"10V", 10}, {"2V", 2},
    {"1k", 1000}, {"10k", 10000}, {"100k", 100000}, {"1M", 1000000}
};
// 将 DMM 模块计算出来的浮点数测量结果，转换成适合 LCD 显示的字符串。
static void formatReading(char *out, size_t capacity, DmmData data)
{
    if (data.range >= sizeof(ranges) / sizeof(ranges[0])) {
        sniprintf(out, capacity, "DMM--:--");
        return;
    }
    const char *range = ranges[data.range].label;
    const bool voltage = data.range <= 2;
    const float magnitude = fabsf(data.result);
    //!isfinite(data.result)	出现 NaN 或无穷大
    //magnitude > limit	超过当前档位量程
    //!voltage && result < 0	电阻测量出现负数
    if (!isfinite(data.result) || magnitude > ranges[data.range].limit ||
        (!voltage && data.result < 0)) {
        sniprintf(out, capacity, "DMM-%s:OL", range);
        return;
    }
    //转化单位，提前转化
    const char *unit = "V";
    float value = magnitude;
    //decimals是需要保留的小数位数，让屏幕的显示尽可能一致
    int decimals = data.range == 0 ? 2 : 3;
    if (!voltage) {
        if (magnitude >= 999950.0f) {
            value /= 1000000.0f;
            unit = "MR";
        } else if (magnitude >= 999.95f) {
            value /= 1000.0f;
            unit = "kR";
        } else {
            unit = "R";
        }
        decimals = value < 10 ? 3 : (value < 100 ? 2 : 1);
    }
    //放大 取整（加0.5四舍五入）
    const unsigned long factor = decimals == 3 ? 1000 : (decimals == 2 ? 100 : 10);
    const unsigned long rounded = (unsigned long)(value * factor + 0.5f);
    const char *sign = data.result < 0 && rounded != 0 ? "-" : "";
    //- 0 表示不足指定宽度时在左侧补零。
    //- * 表示宽度由后面的参数动态指定。
    //- lu 表示 unsigned long 类型。
    sniprintf(out, capacity, "DMM-%s:%s%lu.%0*lu%s", range, sign, rounded / factor,
              decimals, rounded % factor, unit);
}

// 邮箱中的 vPwr 已还原分压比，按 XX.XX V 显示。
static void formatPower(char *out, size_t capacity, float volts)
{
    if (!isfinite(volts) || volts < 0.0f || volts > 99.99f) {
        sniprintf(out, capacity, "Pwr:--V");
        return;
    }
    const unsigned long rounded = (unsigned long)(volts * 100.0f + 0.5f);
    sniprintf(out, capacity, "Pwr:%lu.%02luV", rounded / 100, rounded % 100);
}

void vLCDTask(void *pvParameters)
{
    (void)pvParameters;
    for (;;) {
        if (!LCD_Init()) {
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        // 两个状态框独立更新，档位和读数合并成一个字符串。
        char previous[24] = {0};
        char previousPower[16] = {0};
        for (;;) {
            // 从同一份快照读取稳压电源、档位和读数，peek 不会取走串口任务的数据。
            DmmData data = xGetDmmData();
            char power[16];
            formatPower(power, sizeof(power), data.vPwr);
            if (strcmp(previousPower, power) != 0) {
                if (!LCD_DrawTextBox(POWER_X, STATUS_Y, POWER_WIDTH, STATUS_HEIGHT,
                                     power, 1, LCD_NAVY, LCD_LIGHT_BLUE)) {
                    break;
                }
                strcpy(previousPower, power);
            }
            char reading[24];
            formatReading(reading, sizeof(reading), data);
            if (strcmp(previous, reading) != 0) {
                if (!LCD_DrawTextBox(DMM_X, STATUS_Y, DMM_WIDTH, STATUS_HEIGHT,
                                     reading, 1, LCD_NAVY, LCD_LIGHT_BLUE)) {
                    break;
                }
                strcpy(previous, reading);
            }
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        // SPI 传输失败时延迟重试，重新初始化后重绘两个状态框。
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
