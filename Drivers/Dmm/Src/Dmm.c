/*
 * FileName    : Dmm.c
 * Author      : Admin
 * CreateTime  : 2026-12-17 13:16:00
 * Description : 数字万用表模块，用于测量电阻、电压
 */

#include "Dmm.h"
#include "LCDTask.h"
#include "FreeRTOS.h"
#include "PrintUtil.h"
#include "main.h"
#include "portmacro.h"
#include "stm32f103xe.h"
#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_adc.h"
#include "stm32f1xx_hal_adc_ex.h"
#include "stm32f1xx_hal_gpio.h"
#include "stm32f1xx_hal_tim.h"
#include <stdalign.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
extern ADC_HandleTypeDef hadc1;
extern TIM_HandleTypeDef htim3;
QueueHandle_t emailBox4Dmm;
// 每行是一组采样。列顺序与 main.c 的 ADC Rank 1、2、3 完全对应。
// adcBuf[i][0] 为 PB1 万用表，[1] 为内部参考 VREFINT，[2] 为 PB0 电源分压。
alignas(4) static volatile uint16_t adcBuf[DMM_ADC_SAMPLES][DMM_ADC_CHANNELS];

/**
 * @brief 在 main 中调用一次，先准备好邮箱，再启动 ADC1 的定时采样。无输入参数。
 * @return 无返回值。启动后由 TIM3 触发采样，DMA 写满缓冲区后进入 ADC 回调。
 */
void vDmmInit(void){
    emailBox4Dmm=xQueueCreate(1, sizeof(DmmData));
    configASSERT(emailBox4Dmm != NULL);
    // 启动转换前先校准 ADC1。
    HAL_ADCEx_Calibration_Start(&hadc1);
    // 第二个参数传递数组首地址。第三个参数是传输次数，半字模式下共搬运 8 × 3 次。
    HAL_ADC_Start_DMA(&hadc1, (uint32_t* )adcBuf,sizeof(adcBuf)/sizeof(adcBuf[0][0]));
    // TIM3 每次产生更新事件，就通过 TRGO 触发 ADC1 顺序转换三个通道。
    HAL_TIM_Base_Start(&htim3);


}
/**
 * @brief 读取最新的万用表档位、测量值和电源电压。无输入参数，仅供任务调用。
 * @return 一份 DmmData 副本。邮箱为空时 range 为 UINT8_MAX，两个浮点字段为 NAN。
 * @note xQueuePeek 的等待时间为 0，立即返回。读取后，其他任务仍可读取同一份数据。
 */
DmmData xGetDmmData(void){
    // 首次采样前邮箱为空，避免把未测量的值显示为 0 V。
    DmmData data={.range=UINT8_MAX, .result=NAN, .vPwr=NAN};
    xQueuePeek(emailBox4Dmm,&data,0);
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
/**
 * @brief DMA 写完 8 组采样后，HAL 在中断中调用此函数，计算平均读数并通知 LCD。
 * @param[in] hadc 完成本次采样的 ADC 句柄地址。只有 ADC1 的数据会在这里处理。
 * @return 无返回值。测量结果写入 emailBox4Dmm，刷新请求由 vLCDNotifyDmmFromISR 发出。
 * @note 事件组只传递需要刷新的区域，电压和电阻的具体数值通过邮箱传递。
 */
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef* hadc){
  if(hadc->Instance==ADC1){
        // 三个通道分别求和。此时数组里的值是 12 位 ADC 读数，范围为 0 到 4095。
        uint32_t adcSum = 0;
        // 内部参考通道 VREFINT 的读数之和。
        uint32_t vrefSum = 0;
        // 稳压电源经过分压后的通道读数之和。
        uint32_t vPwrSum = 0;
        for(uint32_t i = 0; i < DMM_ADC_SAMPLES; i++)
        {
        adcSum  += adcBuf[i][0];
        vrefSum += adcBuf[i][1];
        vPwrSum +=adcBuf[i][2];
        }
        // 先转换为 float 再除以 8，保留平均值中的小数部分。
        float adcAverage =(float)adcSum / DMM_ADC_SAMPLES;
        float adcVrefAverage =(float)vrefSum / DMM_ADC_SAMPLES;
        float adcPwrAverage =(float)vPwrSum / DMM_ADC_SAMPLES;
        // 根据内部参考电压的典型值 1.2 V 和对应的 ADC 读数，估算本次 VDDA。
        float vdda =DMM_VREFINT * 4095.0f / adcVrefAverage;
        // vadc 是 PB1 引脚电压。vpwr 在 PB0 引脚电压的基础上乘 13，还原电源输出。
        float vadc =adcAverage * vdda / 4095.0f;
        float vpwr =adcPwrAverage * vdda / 4095.0f * 13;
        // 写邮箱和发送事件共用 woken。只在中断末尾判断一次是否需要请求任务切换。
        BaseType_t woken = pdFALSE;
        uint8_t range = cGetDMMRange();
        DmmData data={.range=range,.result=fGetDmmValue(range, vadc),.vPwr =vpwr} ;
        // 先发布最新数据，再通知 LCD 需要重绘的区域。
        xQueueOverwriteFromISR(emailBox4Dmm, &data, &woken);
        vLCDNotifyDmmFromISR(&data, &woken);
        portYIELD_FROM_ISR(woken);
  }
}       


