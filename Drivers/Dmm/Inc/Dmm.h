/*
 * FileName    : Dmm.h
 * Author      : Admin
 * CreateTime  : 2026-12-17 13:16:16
 * Description : 数字万用表采样接口及邮箱中的数据格式
 */

#ifndef DMM_H
#define DMM_H
#include "main.h"

// 每个通道采样 8 次
#define DMM_ADC_SAMPLES 8U
// ADC1 扫描万用表、内部参考、稳压电源和触发电压 4 个通道
#define DMM_ADC_CHANNELS 4U
// DMA 缓冲区长度，单位为 uint16_t
#define DMM_ADC_BUF_SIZE (DMM_ADC_SAMPLES * DMM_ADC_CHANNELS)
// 内部参考电压典型值，单位为 V
#define DMM_VREFINT 1.2f

// 邮箱中保存的一组测量结果
typedef struct{
    // 档位，0 到 2 为电压档，3 到 6 为电阻档
    uint8_t range;
    // 万用表测量结果，电压单位为 V，电阻单位为 Ω
    float result;
    // 稳压电源输出电压，单位为 V
    float vPwr;
    // 示波器触发电平，单位为 V
    float vTrig;
    // ADC1、ADC3 和 DAC 共用的模拟供电电压，单位为 V
    float vdda;
} DmmData;

// 创建邮箱，启动 ADC1、DMA 和 TIM3
void vDmmInit(void);

// 在任务中读取邮箱中的最新测量结果
DmmData xGetDmmData(void);

// ADC1 采样完成后，在中断中计算测量结果并通知 LCD
void vDmmSampleCompleteFromISR(void);

#endif /* DMM_H */
