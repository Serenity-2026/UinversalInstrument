#include "ScopeCapture.h"
#include "main.h"
#include "task.h"
#include <stdalign.h>

extern ADC_HandleTypeDef hadc3;
extern TIM_HandleTypeDef htim8;

#define SCOPE_SAMPLES 1024U
alignas(4) static volatile uint16_t rawData[SCOPE_SAMPLES];
static volatile bool singleShot;
typedef enum { NOT_READY, WAITING_EDGE, SAMPLING, FRAME_HELD } CaptureState;
static volatile CaptureState state;

static void armFrame(void)
{
    // TIM8 已停止。先准备 DMA，再接收新的上升沿，丢弃上一帧期间的边沿。
    __HAL_TIM_SET_COUNTER(&htim8, 0);
    if (HAL_ADC_Start_DMA(&hadc3, (uint32_t *)rawData, SCOPE_SAMPLES) != HAL_OK) {
        Error_Handler();
    }
    __HAL_DMA_DISABLE_IT(hadc3.DMA_Handle, DMA_IT_HT);
    __HAL_GPIO_EXTI_CLEAR_IT(PA3_EXTI_Pin);
    HAL_NVIC_ClearPendingIRQ(PA3_EXTI_EXTI_IRQn);
    state = WAITING_EDGE;
    HAL_NVIC_EnableIRQ(PA3_EXTI_EXTI_IRQn);
}

void ScopeCapture_Init(void)
{
    HAL_NVIC_DisableIRQ(PA3_EXTI_EXTI_IRQn);
    if (HAL_ADCEx_Calibration_Start(&hadc3) != HAL_OK) {
        Error_Handler();
    }
    armFrame();
}

void ScopeCapture_TriggerFromISR(void)
{
    // GPIO 中断配置早于 ADC3 初始化。未准备好时禁止启动定时器。
    if (state != WAITING_EDGE) {
        return;
    }
    HAL_NVIC_DisableIRQ(PA3_EXTI_EXTI_IRQn);
    state = SAMPLING;
    // 8 MHz / (79 + 1) = 100 kHz，每次 TIM8 更新只转换一次 PA1。
    if (HAL_TIM_Base_Start(&htim8) != HAL_OK) {
        Error_Handler();
    }
}

void ScopeCapture_CompleteFromISR(void)
{
    // DMA 普通模式只搬运一帧，停止 TIM8 不影响 ADC1 的 TIM3。
    if (HAL_TIM_Base_Stop(&htim8) != HAL_OK || HAL_ADC_Stop_DMA(&hadc3) != HAL_OK) {
        Error_Handler();
    }
    if (singleShot) {
        state = FRAME_HELD;
    } else {
        armFrame();
    }
}

void ScopeCapture_SetSingleShot(bool enabled)
{
    // 与 DMA2 完成中断互斥，避免切换模式时重复装载同一帧。
    taskENTER_CRITICAL();
    singleShot = enabled;
    if (!enabled && state == FRAME_HELD) {
        armFrame();
    }
    taskEXIT_CRITICAL();
}
