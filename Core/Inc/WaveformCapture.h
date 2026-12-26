#ifndef WAVEFORM_CAPTURE_H
#define WAVEFORM_CAPTURE_H

#include <stdbool.h>
#include <stdint.h>
//采样次数
#define WAVEFORM_SAMPLE_COUNT  1024U

// 在 GPIO、DMA、ADC3 和 TIM8 初始化之后调用一次，默认自动模式。
void vWaveformInit(void);
// 由初始化或按键任务设置目标采样率（Hz）。正在采集时，等本帧结束再切换。
void vWaveformSetSampleRate(uint32_t sampleRate);
// 按键任务切回自动模式时调用，解除单次采集后的保持状态。
void vWaveformResumeIfHeld(void);
// 由共享的 HAL_ADC_ConvCpltCallback 仅在 ADC3 完成一帧时调用。
void vWaveformCompleteFromISR(void);

// 同时复制最新一帧 12 位原始值和该帧的实际采样率（Hz）。尚无完整帧或复制期间换帧时返回 false，
// 此时应丢弃本次结果，稍后重试。
bool bWaveformCopyLatest(uint16_t samples[WAVEFORM_SAMPLE_COUNT], float *sampleRate);

#endif
