#include "WaveformCapture.h"
#include "main.h"
#include "task.h"
#include <stdalign.h>

extern ADC_HandleTypeDef hadc3;
extern TIM_HandleTypeDef htim8;

typedef enum { NOT_READY, WAITING_EDGE, SAMPLING, FRAME_HELD } CaptureState;
static volatile CaptureState state;
static volatile bool singleShot;

// DMA 每次只写一行。自动模式下交替使用两行，上一帧在下一帧采集期间仍可读取。
alignas(4) static volatile uint16_t rawData[2][WAVEFORM_SAMPLE_COUNT];
static volatile uint32_t completedFrames;

static void waitForEdge(void)
{
    // 禁用 NVIC 期间 EXTI 仍会记录边沿。清掉两处挂起标志，避免旧边沿触发下一帧。
    __HAL_GPIO_EXTI_CLEAR_IT(PA3_EXTI_Pin);
    HAL_NVIC_ClearPendingIRQ(PA3_EXTI_EXTI_IRQn);
    state = WAITING_EDGE;
    HAL_NVIC_EnableIRQ(PA3_EXTI_EXTI_IRQn);
}

void Waveform_Init(void)
{
    HAL_NVIC_DisableIRQ(PA3_EXTI_EXTI_IRQn);
    if (HAL_ADCEx_Calibration_Start(&hadc3) != HAL_OK) {
        Error_Handler();
    }
    // 此时仅等待比较器翻转。ADC3 的 DMA 和 TIM8 都由 PA3 上升沿启动。
    waitForEdge();
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin != PA3_EXTI_Pin) {
        return;
    }
    if (state != WAITING_EDGE) {
        // GPIO 比 ADC3 更早初始化。若上电时已有高频输入，先屏蔽中断，等初始化完成再开。
        HAL_NVIC_DisableIRQ(PA3_EXTI_EXTI_IRQn);
        return;
    }

    // 1. ADC3 采用外部触发。先装好 DMA 目的地址和传输点数，此时尚未采样。
    state = SAMPLING;
    volatile uint16_t *target = rawData[completedFrames & 1U];
    if (HAL_ADC_Start_DMA(&hadc3, (uint32_t *)target, WAVEFORM_SAMPLE_COUNT) != HAL_OK) {
        Error_Handler();
    }

    // 2. 本帧只认第一个上升沿，关闭 EXTI3 和半传输通知，保留 DMA 完成中断。
    HAL_NVIC_DisableIRQ(PA3_EXTI_EXTI_IRQn);
    __HAL_DMA_DISABLE_IT(hadc3.DMA_Handle, DMA_IT_HT);

    // 3. TIM8 触发频率 = 8 MHz / (PSC + 1) / (ARR + 1)。
    // PSC=0、ARR=62，每 7.875 µs 更新一次，TRGO 触发一次 PA1 转换。
    __HAL_TIM_SET_COUNTER(&htim8, 0);
    if (HAL_TIM_Base_Start(&htim8) != HAL_OK) {
        Error_Handler();
    }
}

void Waveform_CompleteFromISR(void)
{
    if (state != SAMPLING) {
        return;
    }

    // DMA2 通道 5 使用普通模式，搬完 1024 个半字即结束一帧（1024 × 7.875 µs = 8.064 ms）。
    // 先切断采样节拍，再停止 ADC3，避免影响仍由 TIM3 驱动的 ADC1。
    if (HAL_TIM_Base_Stop(&htim8) != HAL_OK || HAL_ADC_Stop_DMA(&hadc3) != HAL_OK) {
        Error_Handler();
    }

    ++completedFrames;
    if (singleShot) {
        state = FRAME_HELD;
    } else {
        waitForEdge();
    }
}

void Waveform_SetSingleShot(bool enabled)
{
    // 与 EXTI3 和 DMA2 完成中断互斥。切换模式不打断正在采集的帧。
    taskENTER_CRITICAL();
    singleShot = enabled;
    if (!enabled && state == FRAME_HELD) {
        waitForEdge();
    }
    taskEXIT_CRITICAL();
}

bool Waveform_CopyLatest(uint16_t samples[WAVEFORM_SAMPLE_COUNT])
{
    const uint32_t frame = completedFrames;
    if (frame == 0U || samples == NULL) {
        return false;
    }

    // 读刚写完的那一行。复制时允许中断，若期间换帧，数据可能已被 DMA 重用。
    const volatile uint16_t *source = rawData[(frame - 1U) & 1U];
    for (uint32_t i = 0; i < WAVEFORM_SAMPLE_COUNT; ++i) {
        samples[i] = source[i];
    }
    return frame == completedFrames;
}
