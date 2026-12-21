/*
 * FileName    : Dmm.h
 * Author      : Admin
 * CreateTime  : 2026-12-17 13:16:16
 * Description :
 */

#ifndef DMM_H
#define DMM_H
// 每个通道采样8次
#define DMM_ADC_SAMPLES 8U
// ADC扫描通道数量
#define DMM_ADC_CHANNELS 3U
// DMA缓冲区长度
#define DMM_ADC_BUF_SIZE \
    (DMM_ADC_SAMPLES * DMM_ADC_CHANNELS)
// 内部参考电压典型值
#define DMM_VREFINT 1.2f
#include "main.h"
typedef struct{
    //档位
    uint8_t range;
    //测量结果
    float result;
    //稳压电源电压值
    float vPwr;
} DmmData;


void vDmmInit(void);

DmmData xGetDmmData(void);

#endif /* DMM_H */
