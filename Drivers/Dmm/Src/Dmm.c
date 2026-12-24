/*
 * FileName    : Dmm.c
 * Author      : Admin
 * CreateTime  : 2026-12-17 13:16:00
 * Description : 数字万用表模块，用于测量电阻、电压
 */

#include "Dmm.h"
#include "LCDTask.h"
#include "FreeRTOS.h"
#include "main.h"
#include <stdalign.h>
#include <math.h>
#include <stdint.h>
#include "queue.h"

extern ADC_HandleTypeDef hadc1;
extern TIM_HandleTypeDef htim3;
static QueueHandle_t emailBox4Dmm;
// 每行依次对应 ADC1 Rank 1~4：PB1 万用表、VREFINT、PB0 电源和 PA0 触发电压。
alignas(4) static volatile uint16_t adcBuf[DMM_ADC_SAMPLES][DMM_ADC_CHANNELS];

void vDmmInit(void)
{
    emailBox4Dmm = xQueueCreate(1, sizeof(DmmData));
    configASSERT(emailBox4Dmm != NULL);
    // TIM3 每次更新触发一行，循环 DMA 写完 8 × 4 个半字后产生完成中断。
    if (hadc1.Init.NbrOfConversion != DMM_ADC_CHANNELS ||
        HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK ||
        HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adcBuf, DMM_ADC_BUF_SIZE) != HAL_OK ||
        HAL_TIM_Base_Start(&htim3) != HAL_OK) {
        Error_Handler();
    }
}

DmmData xGetDmmData(void)
{
    // 尚未收到完整采样时，避免把缺失的读数显示为 0 V。
    DmmData data = {.range = UINT8_MAX, .result = NAN, .vPwr = NAN, .vTrig = NAN};
    xQueuePeek(emailBox4Dmm, &data, 0);
    return data;
}

/**
 * @brief 读取档位开关对应的 GPIO 电平。无输入参数。
 * @return 0 至 2 分别对应 50 V、10 V、2 V。3 至 6 分别对应 1 kΩ、10 kΩ、100 kΩ、1 MΩ。
 *         六个输入都为低电平时返回 3，即 1 kΩ 档。
 */
static uint8_t cGetDMMRange(void)
{
    if(HAL_GPIO_ReadPin(PB12_GPIO_Port,PB12_Pin) == GPIO_PIN_SET){
        return 0; // 50V挡
    }
    else if(HAL_GPIO_ReadPin(PB13_GPIO_Port,PB13_Pin) == GPIO_PIN_SET){
        return 1; // 10V挡
    }
    else if(HAL_GPIO_ReadPin(PB14_GPIO_Port,PB14_Pin) == GPIO_PIN_SET){
        return 2; // 2V挡
    }
    else if(HAL_GPIO_ReadPin(PC7_GPIO_Port,PC7_Pin) == GPIO_PIN_SET){
        return 6; // 1M欧姆挡
    }
    else if(HAL_GPIO_ReadPin(PC6_GPIO_Port,PC6_Pin) == GPIO_PIN_SET){
        return 5; // 100k欧姆挡
    }
    else if(HAL_GPIO_ReadPin(PB15_GPIO_Port,PB15_Pin) == GPIO_PIN_SET){
        return 4; // 10k欧姆挡
    }
    else{
        return 3; // 1k欧姆挡
    }
}
/**
 * @brief 根据当前档位和模拟前端的分压关系，把 ADC 引脚电压还原成表笔端的读数。
 * @param[in] Range cGetDMMRange 返回的档位编号，必须在 0 至 6 之间。
 * @param[in] Vadc PB1 引脚上的平均电压，单位 V，已经用 VREFINT 修正参考电压。
 * @return 电压档返回电压值，单位 V。电阻档返回电阻值，单位 Ω。
 *         此函数不判断超量程，LCDTask.c 中的 displayReading 负责决定是否显示 OL。
 */
static float fGetDmmValue(uint8_t Range, float Vadc)
{
    if(Range <= 2) // 电压挡
    {
        const float R1[] = {960.0e3f, 800.0e3f, 0.0f};
        const float R2[] = {40.0e3f, 200.0e3f, 1.0e6f};

        // 先用 2 × Vadc - 2 V 去掉前端的偏置，再按当前档位的分压比还原输入。
        float Vin = (2.0f * Vadc - 2.0f) * (R1[Range] + R2[Range]) / R2[Range];

        return Vin;
    }
    //电阻档
    else{
        const float R3[] = {200.0f, 2.0e3f, 20.0e3f, 200.0e3f};
        // R4 是待测电阻与板上 1 MΩ 电阻并联后的等效阻值，Rin 是反推的待测电阻。
        float R4 = (2.0f * Vadc - 2.0f) / (4.5f - 2.0f * Vadc) * R3[Range - 3];
        float Rin = R4 * 1.0e6f / (1.0e6f - R4);
        return Rin;
    }

    return 0.0f;
}

void vDmmSampleCompleteFromISR(void)
{
    uint32_t adcSum = 0, vrefSum = 0, vPwrSum = 0, trigSum = 0;
    for (uint32_t i = 0; i < DMM_ADC_SAMPLES; i++) {
        adcSum  += adcBuf[i][0];
        vrefSum += adcBuf[i][1];
        vPwrSum += adcBuf[i][2];
        trigSum += adcBuf[i][3];
    }

    // 利用片内 1.2 V 参考估算 VDDA。参考读数为零时不能进行电压换算。
    const float adcVrefAverage = (float)vrefSum / DMM_ADC_SAMPLES;
    const float vdda = vrefSum ? DMM_VREFINT * 4095.0f / adcVrefAverage : NAN;
    const float vadc = (float)adcSum / DMM_ADC_SAMPLES / 4095.0f * vdda;
    const float vpwr = (float)vPwrSum / DMM_ADC_SAMPLES / 4095.0f * vdda * 13.0f;

    // PA0 接比较器负端。正端的 R16、R11 等阻分压，翻转时 Vpa0 = (Vin + 2.5 V) / 2。
    const float adcTrigAverage = (float)trigSum / DMM_ADC_SAMPLES;
    const float vPa0 = adcTrigAverage / 4095.0f * vdda;
    const uint8_t range = cGetDMMRange();
    const DmmData data = {
        .range = range,
        .result = fGetDmmValue(range, vadc),
        .vPwr = vpwr,
        .vTrig = 2.0f * vPa0 - 2.5f
    };

    // 先发布快照，再通知 LCD 任务。所有读数共用一次任务切换请求。
    BaseType_t woken = pdFALSE;
    xQueueOverwriteFromISR(emailBox4Dmm, &data, &woken);
    vLCDNotifyDmmFromISR(&data, &woken);
    portYIELD_FROM_ISR(woken);
}
