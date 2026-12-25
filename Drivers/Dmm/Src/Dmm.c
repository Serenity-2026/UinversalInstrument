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

// 第一维为采样次数，第二维为每次采样的通道
// 每行的顺序和 main.c 中 ADC1 的 Rank 1 到 4 一致
alignas(4) static volatile uint16_t adcBuf[DMM_ADC_SAMPLES][DMM_ADC_CHANNELS];

void vDmmInit(void){
    // 创建长度为 1 的邮箱，只保存最近一次的测量结果
    emailBox4Dmm = xQueueCreate(1, sizeof(DmmData));
    configASSERT(emailBox4Dmm != NULL);

    // ADC1 每次扫描的通道数要和数组的列数一致
    if(hadc1.Init.NbrOfConversion != DMM_ADC_CHANNELS){
        Error_Handler();
    }

    // 校准 ADC1
    if(HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK){
        Error_Handler();
    }

    // 以 DMA 方式启动 ADC1。每次采 4 个通道，采 8 次，共搬运 32 个数据
    if(HAL_ADC_Start_DMA(&hadc1, (uint32_t*)adcBuf, DMM_ADC_BUF_SIZE) != HAL_OK){
        Error_Handler();
    }

    // 启动 TIM3，每次定时器更新触发 ADC1 采样一次，填满数组的一行
    if(HAL_TIM_Base_Start(&htim3) != HAL_OK){
        Error_Handler();
    }
}

DmmData xGetDmmData(void){
    // 第一次采样完成前邮箱为空，用 NAN 表示还没有有效读数
    DmmData data = {0};
    data.range = UINT8_MAX;
    data.result = NAN;
    data.vPwr = NAN;
    data.vTrig = NAN;
    data.vdda = NAN;

    // 只读取，不取走邮箱中的数据。邮箱为空时立即返回上面的初始值
    xQueuePeek(emailBox4Dmm, &data, 0);
    return data;
}

// 读取数字万用表的挡位信息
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

// 根据档位和 PB1 引脚电压，计算表笔端的电压或电阻
static float fGetDmmValue(uint8_t Range, float Vadc)
{
    if(Range <= 2) // 电压挡
    {
        const float R1[] = {960.0e3f, 800.0e3f, 0.0f};
        const float R2[] = {40.0e3f, 200.0e3f, 1.0e6f};

        // 先去掉前端的偏置，再按当前档位的分压比还原输入电压
        float Vin = (2.0f * Vadc - 2.0f) * (R1[Range] + R2[Range]) / R2[Range];

        return Vin;
    }
    //电阻档
    else{
        const float R3[] = {200.0f, 2.0e3f, 20.0e3f, 200.0e3f};
        // R4 是待测电阻与板上 1 MΩ 电阻并联后的阻值
        float R4 = (2.0f * Vadc - 2.0f) / (4.5f - 2.0f * Vadc) * R3[Range - 3];
        // 根据并联公式反推出待测电阻
        float Rin = R4 * 1.0e6f / (1.0e6f - R4);
        return Rin;
    }

    return 0.0f;
}

// DMA 填满 adcBuf 后，main.c 中的 HAL_ADC_ConvCpltCallback 将 ADC1 的数据交给这里处理
void vDmmSampleCompleteFromISR(void){
    // 分别累加每个通道的 8 次采样值
    uint32_t adcSum = 0;
    uint32_t vrefSum = 0;
    uint32_t vPwrSum = 0;
    uint32_t trigSum = 0;

    for(uint32_t i = 0; i < DMM_ADC_SAMPLES; i++)
    {
        adcSum  += adcBuf[i][0]; // PB1 万用表
        vrefSum += adcBuf[i][1]; // 内部参考电压 VREFINT
        vPwrSum += adcBuf[i][2]; // PB0 稳压电源
        trigSum += adcBuf[i][3]; // PA0 触发电压
    }

    // 先转成浮点数再求平均值，保留小数部分
    float adcAverage = (float)adcSum / DMM_ADC_SAMPLES;
    float adcVrefAverage = (float)vrefSum / DMM_ADC_SAMPLES;
    float adcPwrAverage = (float)vPwrSum / DMM_ADC_SAMPLES;
    float adcTrigAverage = (float)trigSum / DMM_ADC_SAMPLES;

    // 已知内部参考电压约为 1.2 V，根据它的 ADC 读数反推供电电压 VDDA
    // 参考读数为 0 时不能做除法，本次电压和电阻读数都无效
    float vdda = NAN;
    if(adcVrefAverage > 0){
        vdda = DMM_VREFINT * 4095.0f / adcVrefAverage;
    }

    // 万用表先算出 PB1 引脚电压，再根据当前档位换算成测量结果
    float vadc = adcAverage / 4095.0f * vdda;
    uint8_t range = cGetDMMRange();
    float result = fGetDmmValue(range, vadc);

    // 稳压电源经过分压后接到 PB0，乘以 13 还原电源输出电压
    float vPb0 = adcPwrAverage / 4095.0f * vdda;
    float vpwr = vPb0 * 13.0f;

    // PA0 接比较器负端。正端信号经过前端电路后为 (输入电压 + 2.5 V) / 2
    // 两端电压相等时达到触发电平，按 1 倍档反推输入端的电压
    float vPa0 = adcTrigAverage / 4095.0f * vdda;
    float vTrig = vPa0 * 2.0f - 2.5f;

    // 将本次测量结果放在一起，写入邮箱
    DmmData data = {0};
    data.range = range;
    data.result = result;
    data.vPwr = vpwr;
    data.vTrig = vTrig;
    data.vdda = vdda;

    BaseType_t woken = pdFALSE;
    xQueueOverwriteFromISR(emailBox4Dmm, &data, &woken);

    // 邮箱更新后再通知 LCD 刷新变化的区域，最后统一判断是否需要切换任务
    vLCDNotifyDmmFromISR(&data, &woken);
    portYIELD_FROM_ISR(woken);
}
