#ifndef WAVEFORM_CAPTURE_H
#define WAVEFORM_CAPTURE_H

#include <stdbool.h>
#include <stdint.h>
//采样次数
#define WAVEFORM_SAMPLE_COUNT  1024U
// TIM8 时钟 / (PSC + 1) / (ARR + 1)
#define WAVEFORM_SAMPLE_RATE_HZ (8000000.0f / (0 + 1) / (62 + 1))  

// 在 GPIO、DMA、ADC3 和 TIM8 初始化之后调用一次，默认自动模式。
void vWaveformInit(void);
// 按键任务切回自动模式时调用，解除单次采集后的保持状态。
void vWaveformResumeIfHeld(void);
// 由共享的 HAL_ADC_ConvCpltCallback 仅在 ADC3 完成一帧时调用。
void vWaveformCompleteFromISR(void);

// 在任务中复制最新一帧 12 位原始值。尚无完整帧或复制期间发生换帧时返回 false，
// 此时应丢弃本次结果，稍后重试。
bool bWaveformCopyLatest(uint16_t samples[WAVEFORM_SAMPLE_COUNT]);

#endif
