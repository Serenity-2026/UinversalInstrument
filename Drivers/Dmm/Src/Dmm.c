/*
 * FileName    : Dmm.c
 * Author      : Admin
 * CreateTime  : 2026-12-17 13:16:00
 * Description : 数字万用表模块，用于测量电阻、电压
 */

#include "Dmm.h"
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
#include <stdint.h>
#include <stdio.h>
#include <string.h>
extern ADC_HandleTypeDef hadc1;
extern TIM_HandleTypeDef htim3;
QueueHandle_t emailBox4Dmm;
//第一维为采样次数，第二维为每次采样几个通道
alignas(4) static volatile uint16_t adcBuf[DMM_ADC_SAMPLES][DMM_ADC_CHANNELS];

void vDmmInit(void){
    emailBox4Dmm=xQueueCreate(1, sizeof(DmmData));
    //启动adc1与timer4
    //校准adc
    HAL_ADCEx_Calibration_Start(&hadc1);
    //以dma方式启动adc
    HAL_ADC_Start_DMA(&hadc1, (uint32_t* )adcBuf,sizeof(adcBuf)/sizeof(adcBuf[0][0]));
    //注入外部启动信号
    HAL_TIM_Base_Start(&htim3);


}
DmmData xGetDmmData(void){
    DmmData data={0};
    xQueuePeek(emailBox4Dmm,&data,0);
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
//根据档位及最后的电压值计算初始万用表读数
static float fGetDmmValue(uint8_t Range, float Vadc)
{
    if(Range <= 2) // 电压挡
    {
        const float R1[] = {960.0e3f, 800.0e3f, 0.0f};
        const float R2[] = {40.0e3f, 200.0e3f, 1.0e6f};

        float Vin = (2.0f * Vadc - 2.0f) * (R1[Range] + R2[Range]) / R2[Range];

        return Vin;
    }
    //电阻档
    else{
        const float R3[] = {200.0f, 2.0e3f, 20.0e3f, 200.0e3f};
        float R4 = (2.0f * Vadc - 2.0f) / (4.5f - 2.0f * Vadc) * R3[Range - 3];
        float Rin = R4 * 1.0e6f / (1.0e6f - R4);
        return Rin;
    }

    return 0.0f;
}
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef* hadc){
  if(hadc->Instance==ADC1){
        //数字万用表采样结果
        uint32_t adcSum = 0;
        //内部参考电源值
        uint32_t vrefSum = 0;
        //内部稳压电源值
        uint32_t vPwrSum = 0;
        for(uint32_t i = 0; i < DMM_ADC_SAMPLES; i++)
        {
        adcSum  += adcBuf[i][0];
        vrefSum += adcBuf[i][1];
        vPwrSum +=adcBuf[i][2];
        }
        //adc检测平均值
        float adcAverage =(float)adcSum / DMM_ADC_SAMPLES;
        //参考电压平均值
        float adcVrefAverage =(float)vrefSum / DMM_ADC_SAMPLES;
        //稳压电源平均值
        float adcPwrAverage =(float)vPwrSum / DMM_ADC_SAMPLES;
        float vdda =DMM_VREFINT * 4095.0f / adcVrefAverage;
        float vadc =adcAverage * vdda / 4095.0f;
        float vpwr =adcPwrAverage * vdda / 4095.0f * 13;
        BaseType_t woken = pdFALSE;
        uint8_t range = cGetDMMRange();
        DmmData data={.range=range,.result=fGetDmmValue(range, vadc),.vPwr =vpwr} ;
        xQueueOverwriteFromISR(emailBox4Dmm, &data , &woken);
        portYIELD_FROM_ISR(woken);
  }
}       


