#include "SignalGenerator.h"
#include "Dmm.h"
#include "GeneratorPanel.h"
#include "main.h"
#include <math.h>
#include <stdalign.h>

#define GENERATOR_MAX_POINTS       1000U
#define GENERATOR_MAX_SAMPLE_RATE  500000U
#define DAC_FULL_SCALE             4095U
#define TWO_PI                     6.283185307f

extern DAC_HandleTypeDef hdac;
extern TIM_HandleTypeDef htim5;

// DMA2 通道 3 按半字循环搬运。数组放在静态区，函数返回后 DMA 仍然需要读取它。
alignas(4) static uint16_t waveform[GENERATOR_MAX_POINTS];
static float sineVolts[GENERATOR_MAX_POINTS];
static bool dmaRunning;

// U14.1 跟随 PA4，U14.2 输出 (Vdac - 1 V) × 2。要让输出为 0 V，PA4 应保持 1 V。
// OFF 时保持 DAC 使能，只用一次 TIM5 更新事件把 1 V 送到 PA4，之后不用定时器和 DMA。
static void vOutputZero(float codesPerVolt)
{
    uint16_t zeroCode = (uint16_t)(1.0f * codesPerVolt + 0.5f);
    if (HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, zeroCode) != HAL_OK ||
        HAL_DAC_Start(&hdac, DAC_CHANNEL_1) != HAL_OK) {
        Error_Handler();
    }
    htim5.Instance->EGR = TIM_EGR_UG;
    __HAL_TIM_CLEAR_FLAG(&htim5, TIM_FLAG_UPDATE);
}

void vSignalGeneratorInit(void)
{
    // 上电时邮箱还没有创建，只保存目标电压。等读到 VDDA 后再换算成 DAC 码值。
    // 相位从 0 到 2π，不重复最后的 2π。PA4 输出 0～2 V，U14.2 转换为 -2～+2 V。
    // U10 电位器再调节幅度，TP1 处的峰峰值由电位器位置决定。
    for (uint32_t i = 0; i < GENERATOR_MAX_POINTS; ++i) {
        float angle = TWO_PI * i / GENERATOR_MAX_POINTS;
        sineVolts[i] = 1.0f + sinf(angle);
    }
}

static void vSetGeneratorSampleRate(uint32_t sampleRate)
{
    // APB1 不分频，TIM5 时钟为 8 MHz。现有五个频率档都可以固定 PSC = 0。
    // DAC 更新率 = TIM5 时钟 / (PSC + 1) / (ARR + 1)。
    uint32_t timerClock = HAL_RCC_GetPCLK1Freq();
    uint32_t timerCounts = (timerClock + sampleRate / 2U) / sampleRate;
    uint32_t arr = timerCounts - 1U;

    __HAL_TIM_SET_PRESCALER(&htim5, 0);
    __HAL_TIM_SET_AUTORELOAD(&htim5, arr);
    // TIM5 开启了预装载。此时 DMA 尚未启动，手动更新只会再次输出零电平并清零计数器。
    htim5.Instance->EGR = TIM_EGR_UG;
    __HAL_TIM_CLEAR_FLAG(&htim5, TIM_FLAG_UPDATE);
}

static void vPrepareWaveformData(GeneratorShape shape, uint32_t numberOfPoints, float codesPerVolt)
{
    uint32_t halfPoints = numberOfPoints / 2U;
    // 直接换算 2 V，避免将 1 V 码值的取整误差放大两倍。
    uint32_t highCode = (uint32_t)(2.0f * codesPerVolt + 0.5f);

    for (uint32_t i = 0; i < numberOfPoints; ++i) {
        if (shape == GENERATOR_SIN) {
            // 1000 点时逐点取，500 点时隔一个点取，始终覆盖完整的一个周期。
            uint32_t index = i * GENERATOR_MAX_POINTS / numberOfPoints;
            float dacCode = sineVolts[index] * codesPerVolt;
            waveform[i] = (uint16_t)(dacCode + 0.5f);
        } else if (shape == GENERATOR_TRIANGLE) {
            // 前半周期从 0 V 线性升到 2 V，后半周期降回 0 V，首尾不重复。
            uint32_t step = i < halfPoints ? i : numberOfPoints - i;
            waveform[i] = (highCode * step + halfPoints / 2U) / halfPoints;
        } else if (shape == GENERATOR_SQUARE) {
            // 前后半周期各占一半，方波占空比为 50%。
            waveform[i] = i < halfPoints ? highCode : 0U;
        }
    }
}

void vSignalGeneratorUpdate(void)
{
    static GeneratorSettings lastSettings;
    static float vdda;
    GeneratorSettings settings = GeneratorPanel_GetSettings();
    // 设置未变时让 DMA 连续输出，不因每次扫描按键或 VDDA 读数波动而重新启动波形。
    if (vdda > 0.0f && settings.shape == lastSettings.shape &&
        settings.frequencyHz == lastSettings.frequencyHz) {
        return;
    }

    // 每次配置只读一次邮箱，整张波形表共用一个 VDDA。输出 0～2 V 要求参考电压至少为 2 V。
    // 首次读数无效时下次扫描再试，之后偶遇无效读数则保留上一次有效值，仍能切回 OFF。
    DmmData data = xGetDmmData();
    if (isfinite(data.vdda) && data.vdda >= 2.0f && data.vdda <= 3.6f) {
        vdda = data.vdda;
    }
    if (vdda == 0.0f) {
        return;
    }
    lastSettings = settings;
    // 12 位 DAC 码值 = 目标电压 × 4095 / VDDA。先算出每伏对应多少个码值。
    float codesPerVolt = DAC_FULL_SCALE / vdda;

    if (dmaRunning) {
        // 先切断触发源，再停止 DMA。这样填写新数组时，DAC 不会读到一半旧数据、一半新数据。
        if (HAL_TIM_Base_Stop(&htim5) != HAL_OK ||
            HAL_DAC_Stop_DMA(&hdac, DAC_CHANNEL_1) != HAL_OK) {
            Error_Handler();
        }
        dmaRunning = false;
    }
    vOutputZero(codesPerVolt);

    // 关闭时仍可在面板上预设频率，等选中波形后再启动输出。
    if (settings.shape == GENERATOR_OFF || settings.frequencyHz == 0U) {
        return;
    }

    // 低频固定每周期 1000 点。超过 500 kHz 时固定更新率，减少每周期的点数。
    uint32_t numberOfPoints = GENERATOR_MAX_POINTS;
    uint32_t sampleRate = settings.frequencyHz * numberOfPoints;
    if (sampleRate > GENERATOR_MAX_SAMPLE_RATE) {
        sampleRate = GENERATOR_MAX_SAMPLE_RATE;
        numberOfPoints = sampleRate / settings.frequencyHz;
    }

    vSetGeneratorSampleRate(sampleRate);
    vPrepareWaveformData(settings.shape, numberOfPoints, codesPerVolt);

    // 第一次 TRGO 输出 DAC 保持寄存器中的值，同时 DMA 装入 waveform[0]。
    // 预装最后一个点，让第一次输出就与数组开头连续。
    uint16_t lastCode = waveform[numberOfPoints - 1U];
    if (HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, lastCode) != HAL_OK ||
        HAL_DAC_Start_DMA(&hdac, DAC_CHANNEL_1, (const uint32_t *)waveform,
                          numberOfPoints, DAC_ALIGN_12B_R) != HAL_OK) {
        Error_Handler();
    }

    // 一个周期结束后由循环 DMA 自动回到数组开头，只保留传输错误中断。
    __HAL_DMA_DISABLE_IT(hdac.DMA_Handle1, DMA_IT_HT | DMA_IT_TC);
    if (HAL_TIM_Base_Start(&htim5) != HAL_OK) {
        Error_Handler();
    }
    dmaRunning = true;
}
