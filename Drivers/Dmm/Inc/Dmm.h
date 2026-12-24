/*
 * FileName    : Dmm.h
 * Author      : Admin
 * CreateTime  : 2026-12-17 13:16:16
 * Description : 数字万用表采样接口及邮箱中的数据格式
 */

#ifndef DMM_H
#define DMM_H
// 每个通道采样8次
#define DMM_ADC_SAMPLES 8U
// ADC扫描通道数量
#define DMM_ADC_CHANNELS 4U
// DMA 缓冲区的半字个数。每组 4 个通道，共 8 组，合计 32 个 uint16_t。
#define DMM_ADC_BUF_SIZE \
    (DMM_ADC_SAMPLES * DMM_ADC_CHANNELS)
// 内部参考电压典型值
#define DMM_VREFINT 1.2f
#include "main.h"
// 邮箱长度为 1。每次采样完成后，所有字段一起更新。
typedef struct{
    // 0、1、2 为 50 V、10 V、2 V 档。3 至 6 为 1 kΩ、10 kΩ、100 kΩ、1 MΩ 档。
    uint8_t range;
    // 万用表输入端的实际读数，电压档单位 V，电阻档单位 Ω。
    float result;
    // 稳压电源输出电压，单位 V，已经还原分压比。
    float vPwr;
    // 示波器触发电平，单位 V。已还原偏置和二分之一的缩放，按前端 1 倍档计算。
    float vTrig;
} DmmData;


/**
 * @brief 创建 DMM 邮箱，启动 ADC1、DMA 和 TIM3。启动时调用一次，无输入参数。
 * @return 无返回值。采样完成后，结果由 ADC 回调写入邮箱。
 */
void vDmmInit(void);

// 由 ADC1 的 DMA 完成中断调用，发布一组测量结果。
void vDmmSampleCompleteFromISR(void);

/**
 * @brief 从任务中读取最新的一组测量值，无输入参数，不等待也不移除邮箱内容。
 * @return 一份 DmmData 副本。首次采样前 range 为 UINT8_MAX，各电压和测量值为 NAN。
 */
DmmData xGetDmmData(void);

#endif /* DMM_H */
